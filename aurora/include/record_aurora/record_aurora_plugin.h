/**
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#pragma once

#include <record_aurora/globals.h>

#include <flutter_aurora/engine_api.h>
#include <client_wrapper/plugin_registrar.h>

#include "globals.h"

namespace flutter = cw;

class PLUGIN_EXPORT RecordAuroraPlugin final : public flutter::Plugin {
public:
    explicit RecordAuroraPlugin(flutter::PluginRegistrar* registrar);

    static void RegisterWithRegistrar(flutter::PluginRegistrar* registrar);

private:
    class Impl;
    std::unique_ptr<Impl, void (*)(Impl*)> impl_;
};

#if defined(__cplusplus)
extern "C" {
#endif

PLUGIN_EXPORT void RecordAuroraPluginRegister(FlutterAuroraPluginContext* context);

#if defined(__cplusplus)
}  // extern "C"
#endif
