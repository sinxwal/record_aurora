/**
 * SPDX-FileCopyrightText: Copyright 2024 Open Mobile Platform LLC <community@omp.ru>
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <iostream>

#include <record_aurora/record_aurora_plugin.h>

#include "record_aurora_plugin_impl.h"

void RecordAuroraPlugin::RegisterWithRegistrar(flutter::PluginRegistrar* registrar) {
  registrar->AddPlugin(std::make_shared<RecordAuroraPlugin>(registrar));
}

RecordAuroraPlugin::RecordAuroraPlugin(flutter::PluginRegistrar* registrar)
    : impl_(new Impl(registrar), [](Impl* ptr) { delete ptr; }) {}

void RecordAuroraPluginRegister(FlutterAuroraPluginContext* context) {
  flutter::PluginRegistrarManager::Register<RecordAuroraPlugin>(context);
}
