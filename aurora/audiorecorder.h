/*
 * SPDX-FileCopyrightText: Copyright 2023-2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef AUDIORECORDER_H
#define AUDIORECORDER_H

#include <iostream>
#include <memory>

#include <QAudioFormat>
#include <QAudioInput>
#include <QAudioRecorder>
#include <QAudioProbe>
#include <QByteArray>
#include <QIODevice>
#include <QObject>
#include <QUrl>

#include <flutter/basic_message_channel.h>
#include <flutter/encodable_value.h>
#include <flutter/event_channel.h>
#include <flutter/event_sink.h>
#include <flutter/event_stream_handler_functions.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar.h>
#include <flutter/standard_message_codec.h>
#include <flutter/standard_method_codec.h>

#include "event_stream_handler.h"

// enum RecordState {
//   pause, record, stop
// };

class AudioRecorder : public QObject {
  Q_OBJECT
  public:
    explicit AudioRecorder(
      const std::string& recorder_id,
      EventStreamHandler<>* stateEventHandler, 
      EventStreamHandler<>* recordEventHandler, 
      QObject* parent = nullptr);
    ~AudioRecorder();

    qreal getCurrentLevel();
    qreal getMaxLevel();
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
    EventStreamHandler<>* m_stateEventHandler;
    EventStreamHandler<>* m_recordEventHandler;

    QAudioRecorder *m_audioRecorder = nullptr;
    QAudioProbe *m_probe = nullptr;

    qreal m_currentLevel = -160;
    qreal m_maxLevel = -160;

    std::string m_recordingPath;

    bool m_isNewRecord;
    bool m_isStreamStart;
    bool m_deleteOnStop;

    QString generateFileName();

  public slots:
    void onRecordError(QMediaRecorder::Error errorMsg);
    void onProbeRecieved(QAudioBuffer buffer);
    void onRecorderStatusChanged(QMediaRecorder::Status status);
};

#endif  // AUDIORECORDER_H
