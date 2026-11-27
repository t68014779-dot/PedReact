LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE    := PedReact
LOCAL_SRC_FILES := main.cpp
LOCAL_CFLAGS    += -O2 -mfloat-abi=softfp -DNDEBUG -std=c++17
LOCAL_C_INCLUDES += $(LOCAL_PATH)   # aca va la carpeta mod/ con amlmod.h y logger.h
LOCAL_LDLIBS    += -llog
include $(BUILD_SHARED_LIBRARY)
