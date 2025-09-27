/*
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <qendian.h>
#include <QDateTime>
#include <QStandardPaths>
#include <QFile>

#include <cmath>

#include <qendian.h>

#include "audiorecorder.h"
#include "record_config.h"

enum RecordState {
  pause, record, stop
};

namespace {
QAudioDeviceInfo getInputAudioDevice(const QString& name) {
  QAudioDeviceInfo device;
  const auto devices = QAudioDeviceInfo::availableDevices(QAudio::AudioInput);

  for (int i = 0; i < devices.size(); ++i) {
    if (devices.at(i).deviceName() == name) {
      device = devices.at(i);
      break;
    }
  }
  return device;
}
}  // namespace

const static qreal s_minimalAmplitude = 0.00;

namespace AudioBufferExtension {

/**
 * \brief Calculates audio amplitude from buffer.
 * \param buffer Buffer for processing.
 * \return amlitude value.
 */
qreal calculateAmplitude(QAudioBuffer buffer)
{
    QAudioFormat format = buffer.format();
    QAudioFormat::SampleType sampleType = format.sampleType();
    QAudioFormat::Endian endianType = format.byteOrder();
    int sampleSize = format.sampleSize();
    const unsigned char *ptr = buffer.constData<unsigned char>();
    quint32 amplitude = 0;
    quint32 maxAmplitude = UINT8_MAX;

    if (sampleSize == 8) {
        if (sampleType == QAudioFormat::UnSignedInt) {
            amplitude = *reinterpret_cast<const quint8 *>(ptr);
        } else if (sampleType == QAudioFormat::SignedInt) {
            amplitude = qAbs(*reinterpret_cast<const qint8 *>(ptr));
        }
    } else if (sampleSize == 16) {
        maxAmplitude = UINT16_MAX;
        if (sampleType == QAudioFormat::UnSignedInt) {
            if (endianType == QAudioFormat::LittleEndian)
                amplitude = qFromLittleEndian<quint16>(ptr);
            else
                amplitude = qFromBigEndian<quint16>(ptr);
        } else if (sampleType == QAudioFormat::SignedInt) {
            if (endianType == QAudioFormat::LittleEndian)
                amplitude = qAbs(qFromLittleEndian<qint16>(ptr));
            else
                amplitude = qAbs(qFromBigEndian<qint16>(ptr));
        }
    } else if (sampleSize == 32) {
        maxAmplitude = UINT32_MAX;
        if (sampleType == QAudioFormat::UnSignedInt) {
            if (endianType == QAudioFormat::LittleEndian)
                amplitude = qFromLittleEndian<quint32>(ptr);
            else
                amplitude = qFromBigEndian<quint32>(ptr);
        } else if (sampleType == QAudioFormat::SignedInt) {
            if (endianType == QAudioFormat::LittleEndian)
                amplitude = qAbs(qFromLittleEndian<qint32>(ptr));
            else
                amplitude = qAbs(qFromBigEndian<qint32>(ptr));
        } else {
            amplitude = qAbs(*reinterpret_cast<const float *>(ptr) * 0x7fffffff);
        }
    }
    qreal currentLevel = (qreal)amplitude / maxAmplitude * 10;
    if (currentLevel > 1)
        currentLevel = 1;
    else if (currentLevel < s_minimalAmplitude)
        currentLevel = s_minimalAmplitude;

    return currentLevel;
}
} // namespace AudioBufferExtension


AudioRecorder::AudioRecorder(
  const std::string& recorder_id,
  EventStreamHandler<>* stateEventHandler, 
  EventStreamHandler<>* recordEventHandler, 
  QObject* parent) : 
    recorder_id_(recorder_id), 
    m_stateEventHandler(stateEventHandler), 
    m_recordEventHandler(recordEventHandler), 
    QObject(parent), 
    m_recordingPath(std::string()),
    m_isNewRecord(true),
    m_isStreamStart(false),
    m_deleteOnStop(false),
    m_currentLevel(0),
    m_maxLevel(0) {

  m_audioRecorder = new QAudioRecorder(this);
  
  m_probe = new QAudioProbe(this);

  m_probe->setSource(m_audioRecorder);

  connect(m_probe, &QAudioProbe::audioBufferProbed, this, &AudioRecorder::onProbeRecieved);

  connect(m_audioRecorder,
          static_cast<void (QMediaRecorder::*)(QMediaRecorder::Error)>(&QMediaRecorder::error),
          this, &AudioRecorder::onRecordError);

  connect(m_audioRecorder, &QAudioRecorder::statusChanged, this,
          &AudioRecorder::onRecorderStatusChanged);

  m_audioRecorder->setVolume(1.0);

  // AudioRecorder::supportedContainers matroska
  // AudioRecorder::supportedContainers ogg
  // AudioRecorder::supportedContainers wav
  // AudioRecorder::supportedContainers avi
  // AudioRecorder::supportedContainers flv
  // AudioRecorder::supportedContainers raw

  // AudioRecorder::supportedAudioCodecs audio/vorbis
  // AudioRecorder::supportedAudioCodecs audio/speex
  // AudioRecorder::supportedAudioCodecs audio/PCM
  // AudioRecorder::supportedAudioCodecs audio/FLAC

  // QStringList containers = m_audioRecorder->supportedContainers();
  // QStringList codecs = m_audioRecorder->supportedAudioCodecs();

  // for (const QString& str : containers) {
  //   std::cerr << "AudioRecorder::supportedContainers " << (str).toStdString() << std::endl;
  // }

  // for (const QString& str : codecs) {
  //   std::cerr << "AudioRecorder::supportedAudioCodecs " << (str).toStdString() << std::endl;
  // }
}

AudioRecorder::~AudioRecorder() {
  std::cerr << "AudioRecorder::~AudioRecorder " << recorder_id_ << std::endl;
  
  // delete m_audioRecorder;
  // m_audioRecorder = nullptr;

  // delete m_probe;
  // m_probe = nullptr;
}

/*!
 * \brief Generates a result file name taking into the current date.
 */
QString AudioRecorder::generateFileName() {
  QDateTime date = QDateTime::currentDateTime();
  QString formattedTime = date.toString("yyyyMMdd_hhmmss");
  return "record_" + formattedTime;
}

qreal AudioRecorder::getCurrentLevel() {
  return m_currentLevel;
}

qreal AudioRecorder::getMaxLevel() {
  return m_maxLevel;
}

std::string AudioRecorder::getRecordingPath() {
  return m_recordingPath;
}

void AudioRecorder::startFile(const std::string& encoder, const std::string& path) {
  std::cerr << "AudioRecorder::startFile encoder=" << encoder << " path=" << path << std::endl;

  stop();

  if (m_isNewRecord) {

    // Available containers: ("matroska", "ogg", "wav", "avi", "flv", "raw")
    // Available audio codecs: ("audio/vorbis", "audio/speex", "audio/PCM", "audio/FLAC")

    QString codec = "audio/vorbis";
    QString format = "ogg";

    auto audioEncoder = record_aurora::AudioEncoder();

    if (encoder == audioEncoder.opus) {
      codec = "audio/vorbis";
      format = "ogg";
    } else if (encoder == audioEncoder.flac) {
      codec = "audio/FLAC";
      format = "ogg";
    } else if (encoder == audioEncoder.pcm16bits) {
      codec = "audio/PCM";
      format = "raw";
    } else if (encoder == audioEncoder.wav) {
      codec = "audio/PCM";
      format = "wav";
    }

    std::cerr << "AudioRecorder::startFile codec=" << codec.toStdString() << " format=" << format.toStdString() << std::endl;

    QAudioEncoderSettings audioSettings;
    audioSettings.setCodec(codec);
    audioSettings.setSampleRate(44100);
    audioSettings.setChannelCount(1);
    audioSettings.setBitRate(16);
    audioSettings.setQuality(QMultimedia::HighQuality);

    m_audioRecorder->setEncodingSettings(audioSettings);
    m_audioRecorder->setContainerFormat(format);

    QString audiofilePath = "";

    if (path.empty()) {
      audiofilePath =
            QString("%1/%2.%3")
                    .arg(QStandardPaths::writableLocation(QStandardPaths::TempLocation),
                         generateFileName(), m_audioRecorder->containerFormat());
    } else {
      audiofilePath = QString::fromStdString(path);
    }

    m_recordingPath = (audiofilePath).toStdString();

    std::cerr << "AudioRecorder::startFile " << m_recordingPath << std::endl;

    m_audioRecorder->setOutputLocation(QUrl(audiofilePath));
  }

  m_audioRecorder->record();
  m_isNewRecord = false;
  m_deleteOnStop = false;
}

void AudioRecorder::startStream(const std::string& encoder) {
  std::cerr << "AudioRecorder::startStream encoder=" << encoder << std::endl;

  stop();

  if (m_isNewRecord) {

    QString codec = "audio/vorbis";
    QString format = "ogg";

    if (encoder == record_aurora::AudioEncoder().opus) {
      codec = "audio/vorbis";
      format = "ogg";
    } else if (encoder == record_aurora::AudioEncoder().flac) {
      codec = "audio/FLAC";
      format = "ogg";
    } else if (encoder == record_aurora::AudioEncoder().pcm16bits) {
      codec = "audio/PCM";
      format = "raw";
    } else if (encoder == record_aurora::AudioEncoder().wav) {
      codec = "audio/PCM";
      format = "wav";
    }

    std::cerr << "AudioRecorder::startStream codec=" << codec.toStdString() << " format=" << format.toStdString() << std::endl;

    QAudioEncoderSettings audioSettings;
    audioSettings.setCodec(codec);
    audioSettings.setSampleRate(44100);
    audioSettings.setChannelCount(1);
    audioSettings.setBitRate(16);
    audioSettings.setQuality(QMultimedia::HighQuality);

    m_audioRecorder->setEncodingSettings(audioSettings);
    m_audioRecorder->setContainerFormat(format);

    QString audiofilePath =
            QString("%1/%2.%3")
                    .arg(QStandardPaths::writableLocation(QStandardPaths::TempLocation),
                         generateFileName(), m_audioRecorder->containerFormat());

    m_recordingPath = (audiofilePath).toStdString();

    std::cerr << "AudioRecorder::startStream " << m_recordingPath << std::endl;

    m_audioRecorder->setOutputLocation(QUrl(audiofilePath));
  }

  m_audioRecorder->record();
  m_isNewRecord = false;
  m_deleteOnStop = false;
}


void AudioRecorder::pause() {
  std::cerr << "AudioRecorder::pause" << std::endl;

  m_audioRecorder->pause();
}

void AudioRecorder::resume() {
  std::cerr << "AudioRecorder::resume" << std::endl;

  m_audioRecorder->record();
}

void AudioRecorder::stop() {
  std::cerr << "AudioRecorder::stop" << std::endl;

  m_audioRecorder->stop();
  m_isNewRecord = true;
}

void AudioRecorder::dispose() {
  std::cerr << "AudioRecorder::dispose" << std::endl;

  stop();

  delete m_audioRecorder;
  m_audioRecorder = nullptr;

  delete m_probe;
  m_probe = nullptr;
}

void AudioRecorder::cancel() {
  m_deleteOnStop = true;
  stop();
}

bool AudioRecorder::isRecording() {
  return m_audioRecorder->state() == QMediaRecorder::State::RecordingState;
}

bool AudioRecorder::isPaused() {
  return m_audioRecorder->state() == QMediaRecorder::State::PausedState;
}

/*!
 * \brief Emits the error signal with the error message when any record error is occurred.
 */
void AudioRecorder::onRecordError(QMediaRecorder::Error errorMsg) {


  std::cerr << "Error " << (m_audioRecorder->errorString()).toStdString() << std::endl;

    // emit error(m_audioRecorder.errorString());
}

/*!
 * \brief Handles the new probe recieving. Processes data and calculate current audio level.
 * \param buffer Audio data from audio recorder.
 */
void AudioRecorder::onProbeRecieved(QAudioBuffer buffer) {

  int maxSample = -160;
  
  qreal currentLevel = AudioBufferExtension::calculateAmplitude(buffer);

  m_currentLevel = 20 * std::log10(currentLevel);

  if ( m_currentLevel > m_maxLevel) {
    m_maxLevel = m_currentLevel;
  }

  // const unsigned char *ptr = buffer.constData<unsigned char>();
  
  // std::cerr << "onProbeRecieved buffer len " << buffer.byteCount() << std::endl;

  // m_currentLevel = AudioBufferExtension::calculateAmplitude(buffer);
  // emit durationChanged(m_audioRecorder.duration());
}

/*!
 * \brief Handles the recorder status changes.
 * \param status New status.
 */
void AudioRecorder::onRecorderStatusChanged(QMediaRecorder::Status status) {

  if (status == QAudioRecorder::LoadedStatus) {
    // emit recorderPrepared();
  } else if (status == QAudioRecorder::RecordingStatus) {
    m_stateEventHandler->Success(std::make_unique<flutter::EncodableValue>(RecordState::record));
  } else if (status == QAudioRecorder::PausedStatus) {
    m_stateEventHandler->Success(std::make_unique<flutter::EncodableValue>(RecordState::pause));
  } else if (status == QAudioRecorder::FinalizingStatus) {
    m_stateEventHandler->Success(std::make_unique<flutter::EncodableValue>(RecordState::stop));

    if (m_deleteOnStop) {
      m_deleteOnStop = false;

      if (!m_recordingPath.empty()) {
        QString myQString = QString::fromStdString(m_recordingPath);

        if (QFile::remove(myQString)) {
          std::cerr << "File deleted successfully: " << m_recordingPath  << std::endl;
        } else {
          std::cerr << "Failed to delete file: " << m_recordingPath << ". Exists: " << QFile::exists(myQString)  << std::endl; // Check if the file still exists
        }
			}
    }
  }
}
