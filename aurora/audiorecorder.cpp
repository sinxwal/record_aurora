/*
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "audiorecorder.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <vector>

#include <ogg/ogg.h>
#include <opus/opus.h>
#include <pulse/error.h>
#include <pulse/simple.h>
#include <vo-aacenc/cmnMemory.h>
#include <vo-aacenc/voAAC.h>

#include "record_config.h"

enum RecordState {
  kPauseState = 0,
  kRecordState = 1,
  kStopState = 2
};

namespace {
constexpr int kSampleRate = 48000;
constexpr int kChannels = 1;
constexpr int kBytesPerSample = 2;
constexpr int kOpusFrameSize = 960; // 20 ms at 48 kHz.
constexpr int kAacFrameSize = 1024;
constexpr int kAacBitrate = 64000;
constexpr int kPcmBufferFrames = 1024;
constexpr int kOpusMaxPacketBytes = 4000;
constexpr int kAacMaxPacketBytes = 8192;

void writeLe16(std::ostream& out, uint16_t value) {
  char bytes[] = {
    static_cast<char>(value & 0xff),
    static_cast<char>((value >> 8) & 0xff),
  };
  out.write(bytes, sizeof(bytes));
}

void writeLe32(std::ostream& out, uint32_t value) {
  char bytes[] = {
    static_cast<char>(value & 0xff),
    static_cast<char>((value >> 8) & 0xff),
    static_cast<char>((value >> 16) & 0xff),
    static_cast<char>((value >> 24) & 0xff),
  };
  out.write(bytes, sizeof(bytes));
}

void writeWavHeader(std::ostream& out, uint32_t dataSize) {
  const uint16_t audioFormat = 1;
  const uint16_t bitsPerSample = 16;
  const uint32_t byteRate = kSampleRate * kChannels * kBytesPerSample;
  const uint16_t blockAlign = kChannels * kBytesPerSample;

  out.seekp(0, std::ios::beg);
  out.write("RIFF", 4);
  writeLe32(out, 36 + dataSize);
  out.write("WAVE", 4);
  out.write("fmt ", 4);
  writeLe32(out, 16);
  writeLe16(out, audioFormat);
  writeLe16(out, kChannels);
  writeLe32(out, kSampleRate);
  writeLe32(out, byteRate);
  writeLe16(out, blockAlign);
  writeLe16(out, bitsPerSample);
  out.write("data", 4);
  writeLe32(out, dataSize);
}

void writeOggPages(ogg_stream_state& stream, std::ofstream& output, bool flush) {
  ogg_page page;
  while ((flush ? ogg_stream_flush(&stream, &page) : ogg_stream_pageout(&stream, &page)) != 0) {
    output.write(reinterpret_cast<const char*>(page.header), page.header_len);
    output.write(reinterpret_cast<const char*>(page.body), page.body_len);
  }
}

void addOggPacket(ogg_stream_state& stream,
                  const unsigned char* data,
                  long size,
                  int bos,
                  int eos,
                  ogg_int64_t granulepos,
                  ogg_int64_t packetno) {
  ogg_packet packet;
  std::memset(&packet, 0, sizeof(packet));
  packet.packet = const_cast<unsigned char*>(data);
  packet.bytes = size;
  packet.b_o_s = bos;
  packet.e_o_s = eos;
  packet.granulepos = granulepos;
  packet.packetno = packetno;
  ogg_stream_packetin(&stream, &packet);
}

std::vector<unsigned char> makeOpusHead() {
  std::vector<unsigned char> header;
  header.reserve(19);
  const char magic[] = "OpusHead";
  header.insert(header.end(), magic, magic + 8);
  header.push_back(1); // Version.
  header.push_back(kChannels);
  const uint16_t preSkip = 312;
  header.push_back(static_cast<unsigned char>(preSkip & 0xff));
  header.push_back(static_cast<unsigned char>((preSkip >> 8) & 0xff));
  const uint32_t inputRate = kSampleRate;
  header.push_back(static_cast<unsigned char>(inputRate & 0xff));
  header.push_back(static_cast<unsigned char>((inputRate >> 8) & 0xff));
  header.push_back(static_cast<unsigned char>((inputRate >> 16) & 0xff));
  header.push_back(static_cast<unsigned char>((inputRate >> 24) & 0xff));
  header.push_back(0); // Output gain LSB.
  header.push_back(0); // Output gain MSB.
  header.push_back(0); // Channel mapping family.
  return header;
}

std::vector<unsigned char> makeOpusTags() {
  const std::string vendor = "record_aurora";
  std::vector<unsigned char> tags;
  const char magic[] = "OpusTags";
  tags.insert(tags.end(), magic, magic + 8);
  const uint32_t vendorLength = static_cast<uint32_t>(vendor.size());
  tags.push_back(static_cast<unsigned char>(vendorLength & 0xff));
  tags.push_back(static_cast<unsigned char>((vendorLength >> 8) & 0xff));
  tags.push_back(static_cast<unsigned char>((vendorLength >> 16) & 0xff));
  tags.push_back(static_cast<unsigned char>((vendorLength >> 24) & 0xff));
  tags.insert(tags.end(), vendor.begin(), vendor.end());
  tags.push_back(0);
  tags.push_back(0);
  tags.push_back(0);
  tags.push_back(0);
  return tags;
}

int makeOggSerial() {
  const auto now = static_cast<unsigned>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  std::mt19937 rng(now);
  return static_cast<int>(rng());
}

void updateLevels(const std::vector<int16_t>& samples, double& currentLevel, double& maxLevel) {
  int peak = 0;
  for (const auto sample : samples) {
    peak = std::max(peak, std::abs(static_cast<int>(sample)));
  }
  const auto normalized = std::max(static_cast<double>(peak) / 32768.0, 0.00000001);
  currentLevel = 20.0 * std::log10(normalized);
  if (currentLevel > maxLevel) {
    maxLevel = currentLevel;
  }
}
}  // namespace

AudioRecorder::AudioRecorder(
  const std::string& recorder_id,
  EventStreamHandler<>* stateEventHandler,
  EventStreamHandler<>* recordEventHandler)
    : recorder_id_(recorder_id),
      m_stateEventHandler(stateEventHandler),
      m_recordEventHandler(recordEventHandler) {}

AudioRecorder::~AudioRecorder() {
  std::cerr << "AudioRecorder::~AudioRecorder " << recorder_id_ << std::endl;
  stop();
}

double AudioRecorder::getCurrentLevel() {
  return m_currentLevel;
}

double AudioRecorder::getMaxLevel() {
  return m_maxLevel;
}

std::string AudioRecorder::getRecordingPath() {
  return m_recordingPath;
}

void AudioRecorder::startFile(const std::string& encoder, const std::string& path) {
  std::cerr << "AudioRecorder::startFile encoder=" << encoder << " path=" << path << std::endl;
  stop();
  startPulseFile(encoder, path);
}

void AudioRecorder::startStream(const std::string& encoder) {
  std::cerr << "AudioRecorder::startStream encoder=" << encoder << std::endl;
  stop();
  startPulseFile(encoder, std::string());
}

void AudioRecorder::pause() {
  std::cerr << "AudioRecorder::pause" << std::endl;
  if (!m_recording) return;
  m_paused = true;
  m_currentLevel = -160.0;
  emitState(kPauseState);
}

void AudioRecorder::resume() {
  std::cerr << "AudioRecorder::resume" << std::endl;
  if (!m_recording) return;
  m_paused = false;
  emitState(kRecordState);
}

void AudioRecorder::stop() {
  std::cerr << "AudioRecorder::stop" << std::endl;
  stopRecorder();
}

void AudioRecorder::dispose() {
  std::cerr << "AudioRecorder::dispose" << std::endl;
  stop();
}

void AudioRecorder::cancel() {
  m_cancelOnStop = true;
  stop();
}

bool AudioRecorder::isRecording() {
  return m_recording && !m_paused;
}

bool AudioRecorder::isPaused() {
  return m_recording && m_paused;
}

std::string AudioRecorder::generateFileName(const std::string& extension) {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
  return "/tmp/record_" + std::to_string(millis) + "." + extension;
}

void AudioRecorder::startPulseFile(const std::string& encoder, const std::string& path) {
  auto audioEncoder = record_aurora::AudioEncoder();
  std::string extension = "ogg";
  if (encoder == audioEncoder.aacLc) {
    extension = "aac";
  } else if (encoder == audioEncoder.wav) {
    extension = "wav";
  } else if (encoder == audioEncoder.pcm16bits) {
    extension = "raw";
  }

  m_recordingPath = path.empty() ? generateFileName(extension) : path;
  m_currentLevel = -160.0;
  m_maxLevel = -160.0;
  m_stopRequested = false;
  m_paused = false;
  m_recording = true;
  m_cancelOnStop = false;

  m_recordThread = std::thread(&AudioRecorder::runPulseRecorder, this, encoder, m_recordingPath);
  emitState(kRecordState);
}

void AudioRecorder::runPulseRecorder(const std::string& encoder, const std::string& path) {
  auto audioEncoder = record_aurora::AudioEncoder();
  if (encoder == audioEncoder.opus) {
    runOggOpusRecorder(path);
    return;
  }
  if (encoder == audioEncoder.aacLc) {
    runAdtsAacRecorder(path);
    return;
  }
  if (encoder == audioEncoder.wav || encoder == audioEncoder.pcm16bits) {
    runPcmRecorder(encoder, path);
    return;
  }

  std::cerr << "AudioRecorder::runPulseRecorder unsupported encoder=" << encoder << std::endl;
  m_recording = false;
  emitState(kStopState);
}

void AudioRecorder::runPcmRecorder(const std::string& encoder, const std::string& path) {
  auto audioEncoder = record_aurora::AudioEncoder();
  const bool writeWav = encoder == audioEncoder.wav;

  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    std::cerr << "AudioRecorder::runPcmRecorder failed to open output " << path << std::endl;
    m_recording = false;
    emitState(kStopState);
    return;
  }

  if (writeWav) {
    writeWavHeader(output, 0);
  }

  pa_sample_spec sampleSpec;
  sampleSpec.format = PA_SAMPLE_S16LE;
  sampleSpec.rate = kSampleRate;
  sampleSpec.channels = kChannels;

  int error = 0;
  pa_simple* pulse = pa_simple_new(
      nullptr, "record_aurora", PA_STREAM_RECORD, nullptr, "record",
      &sampleSpec, nullptr, nullptr, &error);

  if (!pulse) {
    std::cerr << "AudioRecorder::runPcmRecorder pa_simple_new failed: "
              << pa_strerror(error) << std::endl;
    output.close();
    if (m_cancelOnStop) std::remove(path.c_str());
    m_recording = false;
    emitState(kStopState);
    return;
  }

  std::vector<int16_t> buffer(kPcmBufferFrames * kChannels);
  uint32_t dataSize = 0;

  while (!m_stopRequested) {
    if (pa_simple_read(pulse, buffer.data(), buffer.size() * sizeof(int16_t), &error) < 0) {
      std::cerr << "AudioRecorder::runPcmRecorder pa_simple_read failed: "
                << pa_strerror(error) << std::endl;
      break;
    }

    if (m_paused) {
      continue;
    }

    updateLevels(buffer, m_currentLevel, m_maxLevel);
    const auto bytes = static_cast<std::streamsize>(buffer.size() * sizeof(int16_t));
    output.write(reinterpret_cast<const char*>(buffer.data()), bytes);
    dataSize += static_cast<uint32_t>(bytes);
  }

  pa_simple_free(pulse);

  if (writeWav) {
    writeWavHeader(output, dataSize);
  }
  output.close();

  if (m_cancelOnStop) {
    std::remove(path.c_str());
  }

  m_recording = false;
  if (!m_stopRequested) {
    emitState(kStopState);
  }
}

void AudioRecorder::runOggOpusRecorder(const std::string& path) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    std::cerr << "AudioRecorder::runOggOpusRecorder failed to open output " << path << std::endl;
    m_recording = false;
    emitState(kStopState);
    return;
  }

  int opusError = OPUS_OK;
  OpusEncoder* encoder = opus_encoder_create(kSampleRate, kChannels, OPUS_APPLICATION_AUDIO, &opusError);
  if (!encoder || opusError != OPUS_OK) {
    std::cerr << "AudioRecorder::runOggOpusRecorder opus_encoder_create failed: "
              << opus_strerror(opusError) << std::endl;
    output.close();
    m_recording = false;
    emitState(kStopState);
    return;
  }
  opus_encoder_ctl(encoder, OPUS_SET_BITRATE(128000));

  ogg_stream_state oggStream;
  if (ogg_stream_init(&oggStream, makeOggSerial()) != 0) {
    std::cerr << "AudioRecorder::runOggOpusRecorder ogg_stream_init failed" << std::endl;
    opus_encoder_destroy(encoder);
    output.close();
    m_recording = false;
    emitState(kStopState);
    return;
  }

  auto opusHead = makeOpusHead();
  auto opusTags = makeOpusTags();
  addOggPacket(oggStream, opusHead.data(), static_cast<long>(opusHead.size()), 1, 0, 0, 0);
  writeOggPages(oggStream, output, true);
  addOggPacket(oggStream, opusTags.data(), static_cast<long>(opusTags.size()), 0, 0, 0, 1);
  writeOggPages(oggStream, output, true);

  pa_sample_spec sampleSpec;
  sampleSpec.format = PA_SAMPLE_S16LE;
  sampleSpec.rate = kSampleRate;
  sampleSpec.channels = kChannels;

  int pulseError = 0;
  pa_simple* pulse = pa_simple_new(
      nullptr, "record_aurora", PA_STREAM_RECORD, nullptr, "record",
      &sampleSpec, nullptr, nullptr, &pulseError);

  if (!pulse) {
    std::cerr << "AudioRecorder::runOggOpusRecorder pa_simple_new failed: "
              << pa_strerror(pulseError) << std::endl;
    ogg_stream_clear(&oggStream);
    opus_encoder_destroy(encoder);
    output.close();
    if (m_cancelOnStop) std::remove(path.c_str());
    m_recording = false;
    emitState(kStopState);
    return;
  }

  std::vector<int16_t> pcm(kOpusFrameSize * kChannels);
  std::vector<unsigned char> encoded(kOpusMaxPacketBytes);
  std::vector<unsigned char> pendingPacket;
  ogg_int64_t granulePos = 0;
  ogg_int64_t pendingGranulePos = 0;
  ogg_int64_t packetNo = 2;

  while (true) {
    if (m_stopRequested) {
      break;
    }

    if (pa_simple_read(pulse, pcm.data(), pcm.size() * sizeof(int16_t), &pulseError) < 0) {
      std::cerr << "AudioRecorder::runOggOpusRecorder pa_simple_read failed: "
                << pa_strerror(pulseError) << std::endl;
      break;
    }

    if (m_paused) {
      continue;
    }

    updateLevels(pcm, m_currentLevel, m_maxLevel);

    const int encodedBytes = opus_encode(
        encoder, pcm.data(), kOpusFrameSize, encoded.data(), static_cast<opus_int32>(encoded.size()));
    if (encodedBytes < 0) {
      std::cerr << "AudioRecorder::runOggOpusRecorder opus_encode failed: "
                << opus_strerror(encodedBytes) << std::endl;
      break;
    }

    granulePos += kOpusFrameSize;
    if (!pendingPacket.empty()) {
      addOggPacket(oggStream, pendingPacket.data(), static_cast<long>(pendingPacket.size()),
                   0, 0, pendingGranulePos, packetNo++);
      writeOggPages(oggStream, output, false);
    }
    pendingPacket.assign(encoded.begin(), encoded.begin() + encodedBytes);
    pendingGranulePos = granulePos;
  }

  if (pendingPacket.empty()) {
    std::fill(pcm.begin(), pcm.end(), 0);
    const int encodedBytes = opus_encode(
        encoder, pcm.data(), kOpusFrameSize, encoded.data(), static_cast<opus_int32>(encoded.size()));
    if (encodedBytes > 0) {
      pendingPacket.assign(encoded.begin(), encoded.begin() + encodedBytes);
      pendingGranulePos = kOpusFrameSize;
    }
  }

  if (!pendingPacket.empty()) {
    addOggPacket(oggStream, pendingPacket.data(), static_cast<long>(pendingPacket.size()),
                 0, 1, pendingGranulePos, packetNo++);
  }

  writeOggPages(oggStream, output, true);
  pa_simple_free(pulse);
  ogg_stream_clear(&oggStream);
  opus_encoder_destroy(encoder);
  output.close();

  if (m_cancelOnStop) {
    std::remove(path.c_str());
  }

  m_recording = false;
  if (!m_stopRequested) {
    emitState(kStopState);
  }
}

void AudioRecorder::runAdtsAacRecorder(const std::string& path) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if (!output) {
    std::cerr << "AudioRecorder::runAdtsAacRecorder failed to open output " << path << std::endl;
    m_recording = false;
    emitState(kStopState);
    return;
  }

  VO_AUDIO_CODECAPI codecApi;
  std::memset(&codecApi, 0, sizeof(codecApi));
  if (voGetAACEncAPI(&codecApi) != VO_ERR_NONE) {
    std::cerr << "AudioRecorder::runAdtsAacRecorder voGetAACEncAPI failed" << std::endl;
    output.close();
    m_recording = false;
    emitState(kStopState);
    return;
  }

  VO_MEM_OPERATOR memOperator;
  std::memset(&memOperator, 0, sizeof(memOperator));
  memOperator.Alloc = cmnMemAlloc;
  memOperator.Free = cmnMemFree;
  memOperator.Set = cmnMemSet;
  memOperator.Copy = cmnMemCopy;
  memOperator.Check = cmnMemCheck;
  memOperator.Compare = cmnMemCompare;
  memOperator.Move = cmnMemMove;

  VO_CODEC_INIT_USERDATA userData;
  std::memset(&userData, 0, sizeof(userData));
  userData.memflag = VO_IMF_USERMEMOPERATOR;
  userData.memData = &memOperator;

  VO_HANDLE codec = nullptr;
  VO_U32 result = codecApi.Init(&codec, VO_AUDIO_CodingAAC, &userData);
  if (result != VO_ERR_NONE || !codec) {
    std::cerr << "AudioRecorder::runAdtsAacRecorder Init failed result=" << result << std::endl;
    output.close();
    m_recording = false;
    emitState(kStopState);
    return;
  }

  AACENC_PARAM params;
  std::memset(&params, 0, sizeof(params));
  params.sampleRate = kSampleRate;
  params.bitRate = kAacBitrate;
  params.nChannels = kChannels;
  params.adtsUsed = 1;

  result = codecApi.SetParam(codec, VO_PID_AAC_ENCPARAM, &params);
  if (result != VO_ERR_NONE) {
    std::cerr << "AudioRecorder::runAdtsAacRecorder SetParam failed result=" << result << std::endl;
    codecApi.Uninit(codec);
    output.close();
    m_recording = false;
    emitState(kStopState);
    return;
  }

  pa_sample_spec sampleSpec;
  sampleSpec.format = PA_SAMPLE_S16LE;
  sampleSpec.rate = kSampleRate;
  sampleSpec.channels = kChannels;

  int pulseError = 0;
  pa_simple* pulse = pa_simple_new(
      nullptr, "record_aurora", PA_STREAM_RECORD, nullptr, "record",
      &sampleSpec, nullptr, nullptr, &pulseError);

  if (!pulse) {
    std::cerr << "AudioRecorder::runAdtsAacRecorder pa_simple_new failed: "
              << pa_strerror(pulseError) << std::endl;
    codecApi.Uninit(codec);
    output.close();
    if (m_cancelOnStop) std::remove(path.c_str());
    m_recording = false;
    emitState(kStopState);
    return;
  }

  std::vector<int16_t> pcm(kAacFrameSize * kChannels);
  std::vector<unsigned char> encoded(kAacMaxPacketBytes);

  while (!m_stopRequested) {
    if (pa_simple_read(pulse, pcm.data(), pcm.size() * sizeof(int16_t), &pulseError) < 0) {
      std::cerr << "AudioRecorder::runAdtsAacRecorder pa_simple_read failed: "
                << pa_strerror(pulseError) << std::endl;
      break;
    }

    if (m_paused) {
      continue;
    }

    updateLevels(pcm, m_currentLevel, m_maxLevel);

    VO_CODECBUFFER input;
    std::memset(&input, 0, sizeof(input));
    input.Buffer = reinterpret_cast<VO_PBYTE>(pcm.data());
    input.Length = static_cast<VO_U32>(pcm.size() * sizeof(int16_t));

    result = codecApi.SetInputData(codec, &input);
    if (result != VO_ERR_NONE) {
      std::cerr << "AudioRecorder::runAdtsAacRecorder SetInputData failed result=" << result << std::endl;
      break;
    }

    VO_CODECBUFFER outBuffer;
    std::memset(&outBuffer, 0, sizeof(outBuffer));
    outBuffer.Buffer = encoded.data();
    outBuffer.Length = static_cast<VO_U32>(encoded.size());

    VO_AUDIO_OUTPUTINFO outInfo;
    std::memset(&outInfo, 0, sizeof(outInfo));

    result = codecApi.GetOutputData(codec, &outBuffer, &outInfo);
    if (result == VO_ERR_NONE && outBuffer.Length > 0) {
      output.write(reinterpret_cast<const char*>(outBuffer.Buffer),
                   static_cast<std::streamsize>(outBuffer.Length));
    } else if (result != VO_ERR_INPUT_BUFFER_SMALL) {
      std::cerr << "AudioRecorder::runAdtsAacRecorder GetOutputData failed result=" << result << std::endl;
      break;
    }
  }

  pa_simple_free(pulse);
  codecApi.Uninit(codec);
  output.close();

  if (m_cancelOnStop) {
    std::remove(path.c_str());
  }

  m_recording = false;
  if (!m_stopRequested) {
    emitState(kStopState);
  }
}

void AudioRecorder::stopRecorder() {
  const bool wasActive = m_recording || m_paused;
  m_stopRequested = true;
  if (m_recordThread.joinable()) {
    m_recordThread.join();
  }
  m_paused = false;
  m_stopRequested = false;
  m_cancelOnStop = false;
  if (wasActive) {
    emitState(kStopState);
  }
}

void AudioRecorder::emitState(int32_t state) {
  if (!m_stateEventHandler) return;
  m_stateEventHandler->Success(std::make_unique<flutter::EncodableValue>(state));
}
