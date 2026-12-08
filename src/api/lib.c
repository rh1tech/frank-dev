/*
 * frank-dev — cJSON and tiny-regex-c for programs (third_party/cjson,
 * third_party/regex): <cJSON.h> and <re.h> by their own names.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * cJSON allocates on the running program's heap, so what a program leaves is
 * given back when it ends, as its malloc's is.
 */
#include "api/prog.h"
#include "cJSON.h"
#include "re.h"

static void *j_malloc(size_t n) { return heap_alloc(&prog_heap, n); }
static void j_free(void *p) { heap_free(&prog_heap, p); }

static void __attribute__((constructor)) lib_hooks(void) {
    cJSON_Hooks h = {j_malloc, j_free};
    cJSON_InitHooks(&h);
}

#define X(n) {#n, (void *)(n)},
const struct { const char *name; void *addr; } lib_exports[] = {
    X(cJSON_Version)
    X(cJSON_Parse)
    X(cJSON_ParseWithLength)
    X(cJSON_ParseWithOpts)
    X(cJSON_ParseWithLengthOpts)
    X(cJSON_Print)
    X(cJSON_PrintUnformatted)
    X(cJSON_PrintBuffered)
    X(cJSON_PrintPreallocated)
    X(cJSON_Delete)
    X(cJSON_GetArraySize)
    X(cJSON_GetArrayItem)
    X(cJSON_GetObjectItem)
    X(cJSON_GetObjectItemCaseSensitive)
    X(cJSON_HasObjectItem)
    X(cJSON_GetErrorPtr)
    X(cJSON_GetStringValue)
    X(cJSON_GetNumberValue)
    X(cJSON_IsInvalid)
    X(cJSON_IsFalse)
    X(cJSON_IsTrue)
    X(cJSON_IsBool)
    X(cJSON_IsNull)
    X(cJSON_IsNumber)
    X(cJSON_IsString)
    X(cJSON_IsArray)
    X(cJSON_IsObject)
    X(cJSON_IsRaw)
    X(cJSON_CreateNull)
    X(cJSON_CreateTrue)
    X(cJSON_CreateFalse)
    X(cJSON_CreateBool)
    X(cJSON_CreateNumber)
    X(cJSON_CreateString)
    X(cJSON_CreateRaw)
    X(cJSON_CreateArray)
    X(cJSON_CreateObject)
    X(cJSON_CreateStringReference)
    X(cJSON_CreateObjectReference)
    X(cJSON_CreateArrayReference)
    X(cJSON_CreateIntArray)
    X(cJSON_CreateFloatArray)
    X(cJSON_CreateDoubleArray)
    X(cJSON_CreateStringArray)
    X(cJSON_AddItemToArray)
    X(cJSON_AddItemToObject)
    X(cJSON_AddItemToObjectCS)
    X(cJSON_AddItemReferenceToArray)
    X(cJSON_AddItemReferenceToObject)
    X(cJSON_DetachItemViaPointer)
    X(cJSON_DetachItemFromArray)
    X(cJSON_DeleteItemFromArray)
    X(cJSON_DetachItemFromObject)
    X(cJSON_DetachItemFromObjectCaseSensitive)
    X(cJSON_DeleteItemFromObject)
    X(cJSON_DeleteItemFromObjectCaseSensitive)
    X(cJSON_InsertItemInArray)
    X(cJSON_ReplaceItemViaPointer)
    X(cJSON_ReplaceItemInArray)
    X(cJSON_ReplaceItemInObject)
    X(cJSON_ReplaceItemInObjectCaseSensitive)
    X(cJSON_Duplicate)
    X(cJSON_Compare)
    X(cJSON_Minify)
    X(cJSON_AddNullToObject)
    X(cJSON_AddTrueToObject)
    X(cJSON_AddFalseToObject)
    X(cJSON_AddBoolToObject)
    X(cJSON_AddNumberToObject)
    X(cJSON_AddStringToObject)
    X(cJSON_AddRawToObject)
    X(cJSON_AddObjectToObject)
    X(cJSON_AddArrayToObject)
    X(cJSON_SetNumberHelper)
    X(cJSON_SetValuestring)
    X(cJSON_malloc)
    X(cJSON_free)
    X(re_compile) X(re_matchp) X(re_match)
};
#undef X
const unsigned lib_exports_n = sizeof lib_exports / sizeof lib_exports[0];
