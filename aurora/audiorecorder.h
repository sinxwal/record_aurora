/*
 * SPDX-FileCopyrightText: Copyright 2023-2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef AUDIORECORDER_H
#define AUDIORECORDER_H

#include <atomic>
#include <memory>
#include <string>
#include <thread>

#include <client_wrapper/encodable_value.h>

#include "event_stream_handler.h"

namespace flutter = cw;

class AudioRecorder {
  public:
    explicit AudioRecorder(
      const std::string& recorder_id,
      EventStreamHandler<>* stateEventHandler,
      EventStreamHandler<>* recordEventHandler);
    ~AudioRecorder();

    double getCurrentLevel();
    double getMaxLevel();
    std::string getRecordingPath();

    void startFile(const std::string& encoder, const std::string& path);
    void startStream(const std::string& encoder);

    void pause();
    void resume();
    void cancel();
    void dispose();
    void stop();

    bool isRecording();
    bool isPaused();

  private:
    const std::string recorder_id_;
    EventStreamHandler<>* m_stateEventHandler = nullptr;
    EventStreamHandler<>* m_recordEventHandler = nullptr;

    double m_currentLevel = -160.0;
    double m_maxLevel = -160.0;
    std::string m_recordingPath;

    std::atomic_bool m_stopRequested{false};
    std::atomic_bool m_paused{false};
    std::atomic_bool m_recording{false};
    std::atomic_bool m_cancelOnStop{false};
    std::thread m_recordThread;

    std::string generateFileName(const std::string& extension);
    void startPulseFile(const std::string& encoder, const std::string& path);
    void runPulseRecorder(const std::string& encoder, const std::string& path);
    void runPcmRecorder(const std::string& encoder, const std::string& path);
    void runOggOpusRecorder(const std::string& path);
    void runAdtsAacRecorder(const std::string& path);
    void stopRecorder();
    void emitState(int32_t state);
};

#endif  // AUDIORECORDER_H
