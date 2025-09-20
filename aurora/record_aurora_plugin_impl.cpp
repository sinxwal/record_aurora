/**
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <flutter/flutter_aurora.h>

#include "record_aurora_plugin_impl.h"
#include "event_stream_handler.h"
#include "record_config.h"

namespace Methods {
constexpr auto kCreateMethod = "create";
constexpr auto kHasPermissionMethod = "hasPermission";
constexpr auto kIsPausedMethod = "isPaused";
constexpr auto kIsRecordingMethod = "isRecording";
constexpr auto kPauseMethod = "pause";
constexpr auto kStartMethod = "start";
constexpr auto kStartStreamMethod = "startStream";
constexpr auto kStopMethod = "stop";
constexpr auto kResumeMethod = "resume";
constexpr auto kCancelMethod = "cancel";
constexpr auto kDisposeMethod = "dispose";
constexpr auto kGetAmplitudeMethod = "getAmplitude";
constexpr auto kIsEncoderSupportedMethod = "isEncoderSupported";
constexpr auto kListInputDevicesMethod = "listInputDevices";
}

namespace Channels {
    constexpr auto Methods = "com.llfbandit.record/messages";
}  // namespace Channels


//com.llfbandit.record/events/$recorderId
//com.llfbandit.record/eventsRecord/$recorderId

RecordAuroraPlugin::Impl::Impl(flutter::PluginRegistrar* registrar)
    : flutter::BasicPlugin<>(Channels::Methods, registrar->messenger()),
      registrar_(registrar)
    {
}

RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::HandleMethodCall(const std::string& name,
                                                                            const flutter::EncodableValue* arguments) {

    if (name == Methods::kListInputDevicesMethod) {
        return onListInputDevicesMethod();
    }
    
    if (name == Methods::kHasPermissionMethod) {
        return onHasPermissionMethod();
    }

    if (name == Methods::kCreateMethod) {
        return onCreateMethod(arguments);
    }
    
    if (name == Methods::kIsEncoderSupportedMethod) {
        return onIsEncoderSupported(arguments);
    }

    if (!arguments) {
        std::cerr << "HandleMethodCall No arguments provided" << std::endl;
        return Result::BadArgumentsError("No arguments provided.");
    }

    const auto recorder_id = arguments->GetValue<std::string>("recorderId");
    if (!recorder_id) {
        std::cerr << "HandleMethodCall No recorder_id provided" << std::endl;
        return Result::BadArgumentsError("No recorder_id provided.");
    }

    auto recorder = GetRecorder(*recorder_id);
    if (!recorder) {
        return Result::BadArgumentsError("Recorder has not yet been created or has already been disposed.");
    }

    if (name == Methods::kGetAmplitudeMethod) {
        // return onIsRecording();

        auto amp = recorder->getCurrentLevel();
        auto ampMax = recorder->getMaxLevel();

        return Result(flutter::EncodableValue(
				flutter::EncodableMap({
					{flutter::EncodableValue("current"), flutter::EncodableValue(amp)},
					{flutter::EncodableValue("max"), flutter::EncodableValue(ampMax)}
					})
                ));
    }

    if (name == Methods::kIsRecordingMethod) {
        return Result(flutter::EncodableValue(recorder->isRecording()));
    }


    if (name == Methods::kIsPausedMethod) {
        return Result(flutter::EncodableValue(recorder->isPaused()));
    }

    if (name == Methods::kStartMethod) {
        return onStartMethod(arguments, recorder);
    }

    if (name == Methods::kStartStreamMethod) {
        return onStartStreamMethod(arguments, recorder);
    }

    if (name == Methods::kPauseMethod) {

        recorder->pause();

        return Result(flutter::EncodableValue());
    }

    if (name == Methods::kStopMethod) {
        
        auto recordingPath = recorder->getRecordingPath();

        recorder->stop();

        return Result(flutter::EncodableValue(recordingPath));
    }

    if (name == Methods::kResumeMethod) {

        recorder->resume();

        return Result(flutter::EncodableValue());
    } 

    if (name == Methods::kCancelMethod) {

        recorder->cancel();

        return Result(flutter::EncodableValue());
    } 

    if (name == Methods::kDisposeMethod) {

        recorder->dispose();

        recorders_.erase(*recorder_id);

        return Result(flutter::EncodableValue());
    } 

    return Result(flutter::NotImplemented());
}

RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::onListInputDevicesMethod() {

    flutter::EncodableList devicesList;

    const auto devices = QAudioDeviceInfo::availableDevices(QAudio::AudioInput);

    for (int i = 0; i < devices.size(); ++i) {
        const auto name = devices.at(i).deviceName();

        std::cerr << (name.toStdString()) << "\n";

        devicesList.push_back(flutter::EncodableMap({
            {flutter::EncodableValue("id"), flutter::EncodableValue(name.toStdString())},
            {flutter::EncodableValue("label"), flutter::EncodableValue(name.toStdString())}
        }));
    }

  return Result(devicesList);
}

RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::onHasPermissionMethod() {
  return Result(true);
}


RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::onIsEncoderSupported(const flutter::EncodableValue* arguments) {
    if (!arguments) {
        std::cerr << "onIsEncoderSupported No arguments provided" << std::endl;
        return Result::BadArgumentsError("No arguments provided.");
    }

    const auto encoder = arguments->GetValue<std::string>("encoder");
    if (!encoder) {
        std::cerr << "onIsEncoderSupported No encoder provided" << std::endl;
        return Result::BadArgumentsError("No encoder provided.");
    }

    std::cerr << "onIsEncoderSupported encoder=" << *encoder << std::endl;

    auto audioEncoder = record_aurora::AudioEncoder();

    if (*encoder == audioEncoder.opus) return Result(true); 
    if (*encoder == audioEncoder.flac) return Result(true); 
    if (*encoder == audioEncoder.pcm16bits) return Result(true); 
    if (*encoder == audioEncoder.wav) return Result(true); 

    return Result(false);
}

RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::onCreateMethod(const flutter::EncodableValue* arguments) {
    if (!arguments) {
        std::cerr << "onStartMethod No arguments provided" << std::endl;
        return Result::BadArgumentsError("No arguments provided.");
    }

    const auto recorder_id = arguments->GetValue<std::string>("recorderId");
    if (!recorder_id) {
        std::cerr << "onStartMethod No recorder_id provided" << std::endl;
        return Result::BadArgumentsError("No recorder_id provided.");
    }

    CreateRecorder(*recorder_id);

    return Result(flutter::EncodableValue());
}

RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::onStartStreamMethod(const flutter::EncodableValue* arguments, AudioRecorder* recorder) {
    if (!arguments) {
        std::cerr << "onStartStreamMethod No arguments provided" << std::endl;
        return Result::BadArgumentsError("No arguments provided.");
    }

    // const auto recorder_id = arguments->GetValue<std::string>("recorderId");
    // if (!recorder_id) {
    //     std::cerr << "onStartStreamMethod No recorder_id provided" << std::endl;
    //     return Result::BadArgumentsError("No recorder_id provided.");
    // }

    const auto encoder = arguments->GetValue<std::string>("encoder");

    std::cerr << "onCreateMethod encoder=" << *encoder << std::endl;

    recorder->startStream(*encoder);

    return Result(flutter::EncodableValue());
}

RecordAuroraPlugin::Impl::Result RecordAuroraPlugin::Impl::onStartMethod(const flutter::EncodableValue* arguments, AudioRecorder* recorder) {
    if (!arguments) {
        std::cerr << "onCreateMethod No arguments provided" << std::endl;
        return Result::BadArgumentsError("No arguments provided.");
    }

    // const auto recorder_id = arguments->GetValue<std::string>("recorderId");
    // if (!recorder_id) {
    //     std::cerr << "onCreateMethod No recorder_id provided" << std::endl;
    //     return Result::BadArgumentsError("No recorder_id provided.");
    // }

    const auto file_path = arguments->GetValue<std::string>("path");
    
    std::cerr << "onCreateMethod path=" << *file_path << std::endl;

    const auto encoder = arguments->GetValue<std::string>("encoder");

    std::cerr << "onCreateMethod encoder=" << *encoder << std::endl;

    recorder->startFile(*encoder, *file_path);

    return Result();
}

AudioRecorder* RecordAuroraPlugin::Impl::GetRecorder(const std::string& recorder_id) {
    auto it = recorders_.find(recorder_id);
    if (it != recorders_.end()) {
        return it->second.get();
    }
    return nullptr;
}

void RecordAuroraPlugin::Impl::CreateRecorder(const std::string& recorder_id) {

    std::cerr << "CreateRecorder method_name=" << recorder_id << std::endl;

    // InitializeStateEventChannel(recorder_id);
    // InitializeRecordEventChannel(recorder_id);
    InitializeRecorder(recorder_id);
}

void RecordAuroraPlugin::Impl::InitializeStateEventChannel(const std::string& recorder_id) {
    // // State event channel
    // auto event_channel = std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
    //     registrar_->messenger(), "com.llfbandit.record/events/" + recorder_id,
    //     &flutter::StandardMethodCodec::GetInstance());

    // auto const on_listen = [this, id = recorder_id](const flutter::EncodableValue*,
    //                                               std::unique_ptr<flutter::EventSink<flutter::EncodableValue>>&& events)
    //     -> std::unique_ptr<flutter::StreamHandlerError<flutter::EncodableValue>> {
    //     this->event_sinks_[id] = std::move(events);
    //     return nullptr;
    // };

    // auto const on_cancel =
    //     [](const flutter::EncodableValue*) -> std::unique_ptr<flutter::StreamHandlerError<flutter::EncodableValue>> {
    //     return nullptr;
    // };

    // auto event_channel_handler =
    //     std::make_unique<flutter::StreamHandlerFunctions<flutter::EncodableValue>>(on_listen, on_cancel);

    // event_channel->SetStreamHandler(std::move(event_channel_handler));


    // // State event channel
    // auto eventChannel = std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
    //     registrar_->messenger(), "com.llfbandit.record/events/" + recorder_id,
    //     &flutter::StandardMethodCodec::GetInstance());

    // auto eventHandler = new EventStreamHandler<>();
    // std::unique_ptr<flutter::StreamHandler<flutter::EncodableValue>> pStateEventHandler{static_cast<flutter::StreamHandler<flutter::EncodableValue>*>(eventHandler)};
    // eventChannel->SetStreamHandler(std::move(pStateEventHandler));
}

void RecordAuroraPlugin::Impl::InitializeRecordEventChannel(const std::string& recorder_id) {
    // // Record event channel
    // auto event_channel = std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
    //     registrar_->messenger(), "com.llfbandit.record/eventsRecord/" + recorder_id,
    //     &flutter::StandardMethodCodec::GetInstance());

    // auto const on_listen = [this, id = recorder_id](const flutter::EncodableValue*,
    //                                               std::unique_ptr<flutter::EventSink<flutter::EncodableValue>>&& events)
    //     -> std::unique_ptr<flutter::StreamHandlerError<flutter::EncodableValue>> {
    //     this->record_event_sinks_[id] = std::move(events);
    //     return nullptr;
    // };

    // auto const on_cancel =
    //     [](const flutter::EncodableValue*) -> std::unique_ptr<flutter::StreamHandlerError<flutter::EncodableValue>> {
    //     return nullptr;
    // };

    // auto event_channel_handler =
    //     std::make_unique<flutter::StreamHandlerFunctions<flutter::EncodableValue>>(on_listen, on_cancel);

    // event_channel->SetStreamHandler(std::move(event_channel_handler));


    // // Record stream event channel
    // auto eventRecordChannel = std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
    //     registrar_->messenger(), "com.llfbandit.record/eventsRecord/" + recorder_id,
    //     &StandardMethodCodec::GetInstance());

    // auto eventRecordHandler = new EventStreamHandler<>();
    // std::unique_ptr<flutter::StreamHandler<flutter::EncodableValue>> pRecordEventHandler{static_cast<flutter::StreamHandler<flutter::EncodableValue>*>(eventRecordHandler)};
    // eventRecordChannel->SetStreamHandler(std::move(pRecordEventHandler));
}

void RecordAuroraPlugin::Impl::InitializeRecorder(const std::string& recorder_id) {
    // State event channel
    auto eventChannel = std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
        registrar_->messenger(), "com.llfbandit.record/events/" + recorder_id,
        &flutter::StandardMethodCodec::GetInstance());

    auto eventHandler = new EventStreamHandler<>();
    std::unique_ptr<flutter::StreamHandler<flutter::EncodableValue>> pStateEventHandler{static_cast<flutter::StreamHandler<flutter::EncodableValue>*>(eventHandler)};
    eventChannel->SetStreamHandler(std::move(pStateEventHandler));

    // Record stream event channel
    auto eventRecordChannel = std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
        registrar_->messenger(), "com.llfbandit.record/eventsRecord/" + recorder_id,
        &StandardMethodCodec::GetInstance());

    auto eventRecordHandler = new EventStreamHandler<>();
    std::unique_ptr<flutter::StreamHandler<flutter::EncodableValue>> pRecordEventHandler{static_cast<flutter::StreamHandler<flutter::EncodableValue>*>(eventRecordHandler)};
    eventRecordChannel->SetStreamHandler(std::move(pRecordEventHandler));

    auto recorder = std::make_unique<AudioRecorder>(
        recorder_id, 
        eventHandler,
        eventRecordHandler
    );
    recorders_[recorder_id] = std::move(recorder);
}