/**
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#pragma once

#include <record_aurora/globals.h>

#include <flutter/plugin_registrar.h>

#include "globals.h"


class PLUGIN_EXPORT RecordAuroraPlugin final : public flutter::Plugin {
public:
    explicit RecordAuroraPlugin(flutter::PluginRegistrar* registrar);

    static void RegisterWithRegistrar(flutter::PluginRegistrar* registrar);

private:
    class Impl;
    std::unique_ptr<Impl, void (*)(Impl*)> impl_;
};