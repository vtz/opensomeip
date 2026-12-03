/********************************************************************************
 * Copyright (c) 2025 Vinicius Tadeu Zein
 *
 * See the NOTICE file(s) distributed with this work for additional
 * information regarding copyright ownership.
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

/**
 * @file export.h
 * @brief Export macro for the supported C++ API.
 *
 * Shared builds of opensomeip hide symbols by default. OPENSOMEIP_API marks
 * the classes and free functions callers are supposed to use, the same way
 * OPENSOMEIP_CAPI_API marks the C ABI. Static builds leave the macro empty.
 *
 * The shared library is built with OPENSOMEIP_SHARED and OPENSOMEIP_BUILDING.
 * Consumers of that shared library are built with OPENSOMEIP_SHARED only.
 */

#ifndef SOMEIP_COMMON_EXPORT_H
#define SOMEIP_COMMON_EXPORT_H

#if defined(OPENSOMEIP_SHARED)
#  if defined(_WIN32) || defined(__CYGWIN__)
#    ifdef OPENSOMEIP_BUILDING
#      define OPENSOMEIP_API __declspec(dllexport)
#    else
#      define OPENSOMEIP_API __declspec(dllimport)
#    endif
#  elif defined(__GNUC__) || defined(__clang__)
#    define OPENSOMEIP_API __attribute__((visibility("default")))
#  else
#    define OPENSOMEIP_API
#  endif
#else
#  define OPENSOMEIP_API
#endif

#endif  // SOMEIP_COMMON_EXPORT_H
