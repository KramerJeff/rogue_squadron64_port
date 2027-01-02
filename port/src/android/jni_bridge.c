#include <android/log.h>
#include <jni.h>
#include <stdio.h>
#include <string.h>

#include <SDL.h>
#include <SDL_system.h>

#include "jni_bridge.h"

#define SOURCE_GAMEPAD 0x00000401
#define SOURCE_JOYSTICK 0x01000010

static void call_activity(const char *name, const char *signature, const char *message, int flag) {
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jobject activity;
    jclass cls;
    jmethodID method;

    if (env == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, "rs64", "no JNI environment for GameActivity.%s", name);
        return;
    }
    activity = (jobject)SDL_AndroidGetActivity();
    if (activity == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, "rs64", "no activity for GameActivity.%s", name);
        return;
    }
    cls = (*env)->GetObjectClass(env, activity);
    method = (*env)->GetMethodID(env, cls, name, signature);
    if (method == NULL) {
        (*env)->ExceptionClear(env);
        __android_log_print(ANDROID_LOG_ERROR, "rs64", "the activity has no %s%s", name, signature);
    } else if (message != NULL) {
        jstring text = (*env)->NewStringUTF(env, message);
        (*env)->CallVoidMethod(env, activity, method, text);
        (*env)->DeleteLocalRef(env, text);
    } else if (flag >= 0) {
        (*env)->CallVoidMethod(env, activity, method, (jboolean)(flag != 0));
    } else {
        (*env)->CallVoidMethod(env, activity, method);
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionDescribe(env);
        (*env)->ExceptionClear(env);
    }
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, activity);
}

void rs64_android_request_relaunch(void) {
    fprintf(stderr, "rs64: the library's image lands on the arena; relaunching\n");
    call_activity("relaunch", "()V", NULL, -1);
}

void rs64_android_fatal(const char *message) {
    fprintf(stderr, "rs64: %s\n", message);
    call_activity("fatal", "(Ljava/lang/String;)V", message, -1);
}

void rs64_android_rom_rejected(const char *message) {
    call_activity("romRejected", "(Ljava/lang/String;)V", message, -1);
}

void rs64_android_vibrate(int on) {
    call_activity("vibrate", "(Z)V", NULL, on != 0);
}

void rs64_android_bottom_ready(void) {
    call_activity("bottomReady", "()V", NULL, -1);
}

static int jni_failed(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return 1;
    }
    return 0;
}

int rs64_android_battery(Rs64Battery *out) {
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jobject activity = env != NULL ? (jobject)SDL_AndroidGetActivity() : NULL;
    jintArray values = NULL;
    jmethodID method;
    jclass cls;
    jint got[5];
    int ok = 0;

    if (activity == NULL) {
        return 0;
    }
    cls = (*env)->GetObjectClass(env, activity);
    method = (*env)->GetMethodID(env, cls, "battery", "()[I");
    if (!jni_failed(env) && method != NULL) {
        values = (jintArray)(*env)->CallObjectMethod(env, activity, method);
    }
    if (!jni_failed(env) && values != NULL && (*env)->GetArrayLength(env, values) == 5) {
        (*env)->GetIntArrayRegion(env, values, 0, 5, got);
        out->milliamps = got[0];
        out->millivolts = got[1];
        out->plugged = got[2];
        out->percent = got[3];
        out->charge_mah = got[4];
        ok = 1;
    }
    if (values != NULL) {
        (*env)->DeleteLocalRef(env, values);
    }
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, activity);
    return ok;
}

static int add_internal_pad(JNIEnv *env, jclass cls, jobject device, Rs64PadId *out) {
    jmethodID get_sources = (*env)->GetMethodID(env, cls, "getSources", "()I");
    jmethodID is_external = (*env)->GetMethodID(env, cls, "isExternal", "()Z");
    jmethodID get_name = (*env)->GetMethodID(env, cls, "getName", "()Ljava/lang/String;");
    jmethodID get_vendor = (*env)->GetMethodID(env, cls, "getVendorId", "()I");
    jmethodID get_product = (*env)->GetMethodID(env, cls, "getProductId", "()I");
    jint sources;
    jstring name;
    int external;

    if (jni_failed(env) || get_sources == NULL || is_external == NULL || get_name == NULL || get_vendor == NULL ||
        get_product == NULL) {
        return 0;
    }
    sources = (*env)->CallIntMethod(env, device, get_sources);
    if (jni_failed(env) || ((sources & SOURCE_GAMEPAD) != SOURCE_GAMEPAD && (sources & SOURCE_JOYSTICK) != SOURCE_JOYSTICK)) {
        return 0;
    }
    external = (*env)->CallBooleanMethod(env, device, is_external);
    if (jni_failed(env)) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    name = (jstring)(*env)->CallObjectMethod(env, device, get_name);
    if (!jni_failed(env) && name != NULL) {
        const char *chars = (*env)->GetStringUTFChars(env, name, NULL);
        if (chars != NULL) {
            snprintf(out->name, sizeof(out->name), "%s", chars);
            (*env)->ReleaseStringUTFChars(env, name, chars);
        }
        (*env)->DeleteLocalRef(env, name);
    }
    if (!rs64_input_is_own_pad(out->name, external)) {
        return 0;
    }
    out->vendor = (*env)->CallIntMethod(env, device, get_vendor);
    out->product = (*env)->CallIntMethod(env, device, get_product);
    if (jni_failed(env)) {
        return 0;
    }
    fprintf(stderr, "rs64: built-in pad %s %04x:%04x\n", out->name, out->vendor, out->product);
    return 1;
}

int rs64_android_internal_pads(Rs64PadId *out, int max) {
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jclass cls;
    jmethodID get_ids;
    jmethodID get_device;
    jintArray ids;
    jint *list;
    jsize n;
    jsize i;
    int count = 0;

    if (env == NULL) {
        return 0;
    }
    cls = (*env)->FindClass(env, "android/view/InputDevice");
    if (jni_failed(env) || cls == NULL) {
        return 0;
    }
    get_ids = (*env)->GetStaticMethodID(env, cls, "getDeviceIds", "()[I");
    get_device = (*env)->GetStaticMethodID(env, cls, "getDevice", "(I)Landroid/view/InputDevice;");
    if (jni_failed(env) || get_ids == NULL || get_device == NULL) {
        (*env)->DeleteLocalRef(env, cls);
        return 0;
    }
    ids = (jintArray)(*env)->CallStaticObjectMethod(env, cls, get_ids);
    if (jni_failed(env) || ids == NULL) {
        (*env)->DeleteLocalRef(env, cls);
        return 0;
    }
    n = (*env)->GetArrayLength(env, ids);
    list = (*env)->GetIntArrayElements(env, ids, NULL);
    for (i = 0; list != NULL && i < n && count < max; i++) {
        jobject device = (*env)->CallStaticObjectMethod(env, cls, get_device, list[i]);
        if (jni_failed(env) || device == NULL) {
            continue;
        }
        count += add_internal_pad(env, cls, device, &out[count]);
        (*env)->DeleteLocalRef(env, device);
    }
    if (list != NULL) {
        (*env)->ReleaseIntArrayElements(env, ids, list, JNI_ABORT);
    }
    (*env)->DeleteLocalRef(env, ids);
    (*env)->DeleteLocalRef(env, cls);
    return count;
}
