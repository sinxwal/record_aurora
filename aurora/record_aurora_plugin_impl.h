/**
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef FLUTTER_PLUGIN_RECOR_AURORA_PLUGIN_H
#define FLUTTER_PLUGIN_RECOR_AURORA_PLUGIN_H

#include <client_wrapper/basic_plugin.h>
#include <client_wrapper/event_channel.h>
#include <client_wrapper/method_channel.h>
#include <client_wrapper/event_sink.h>
#include <client_wrapper/event_stream_handler_functions.h>

#include <record_aurora/record_aurora_plugin.h>

#include "audiorecorder.h"

class RecordAuroraPlugin::Impl final : public flutter::BasicPlugin<> {
public:
    using EventChannel = flutter::EventChannel<>;

    using EventSink = flutter::EventSink<>;
    using EventSinkPtr = std::unique_ptr<EventSink>;

    using StreamHandlerFunctions = flutter::StreamHandlerFunctions<>;

    using StreamHandlerError = flutter::StreamHandlerError<>;
    using StreamHandlerErrorPtr = std::unique_ptr<StreamHandlerError>;

    explicit Impl(flutter::PluginRegistrar* registrar);

private:
    Result HandleMethodCall(const std::string& name, const flutter::EncodableValue* arguments) final;

    // Methods MethodCall
    Result onListInputDevicesMethod();
    Result onHasPermissionMethod();
    Result onIsEncoderSupported(const flutter::EncodableValue* arguments);

    Result onStartMethod(const flutter::EncodableValue* arguments, AudioRecorder* recorder);
    Result onStartStreamMethod(const flutter::EncodableValue* arguments, AudioRecorder* recorder);

    // Result onIsRecording();
    Result onCreateMethod(const flutter::EncodableValue* arguments);

    AudioRecorder* GetRecorder(const std::string& recorder_id);

    void CreateRecorder(const std::string& recorder_id);
    
    void InitializeRecorder(const std::string& recorder_id);
    void InitializeStateEventChannel(const std::string& recorder_id);
    void InitializeRecordEventChannel(const std::string& recorder_id);

    std::map<std::string, std::unique_ptr<AudioRecorder>> recorders_;

    flutter::PluginRegistrar* registrar_;
};

#endif /* FLUTTER_PLUGIN_RECOR_AURORA_PLUGIN_H */
