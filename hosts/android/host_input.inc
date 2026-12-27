// host_input.inc: gamepads, keys and where an element is, between the core and UiPads.java.
// Part of host.cpp, which #includes it (one translation unit).

#define UI_PADS(name) extern "C" JNIEXPORT void JNICALL Java_org_eskiu_ui_UiPads_##name
UI_PADS(nativeGamepad)(JNIEnv *current, jclass, jint pad, jint kind, jint connected) {
    env = current; ui_dispatch_gamepad(pad, kind, connected);
}
UI_PADS(nativeButton)(JNIEnv *current, jclass, jint pad, jint button, jint down) {
    env = current; ui_dispatch_gamepad_button(pad, button, down);
}
UI_PADS(nativeAxes)(JNIEnv *current, jclass, jint pad, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat lt, jfloat rt) {
    env = current; ui_dispatch_gamepad_axes(pad, lx, ly, rx, ry, lt, rt);
}
UI_PADS(nativeKind)(JNIEnv *current, jclass, jint kind) { env = current; ui_dispatch_input_kind(kind); }
#undef UI_PADS
extern "C" JNIEXPORT jint JNICALL Java_org_eskiu_ui_UiPads_nativeKey(JNIEnv *current, jclass, jint button) {
    env = current;
    return ui_dispatch_key(button);
}

extern "C" int ui_host_frame_of(int id, int *x, int *y, int *width, int *height) {
    static jclass pads;
    static jmethodID frameMethod;
    if (!pads) {
        jclass found = ui_find_class("org/eskiu/ui/UiPads");
        pads = (jclass)env->NewGlobalRef(found);
        env->DeleteLocalRef(found);
        frameMethod = env->GetStaticMethodID(pads, "frameOf", "(I)[I");
    }
    jintArray answer = (jintArray)env->CallStaticObjectMethod(pads, frameMethod, id);
    checked();
    jint frame[5];
    env->GetIntArrayRegion(answer, 0, 5, frame);
    env->DeleteLocalRef(answer);
    *x = frame[1]; *y = frame[2]; *width = frame[3]; *height = frame[4];
    return frame[0];
}
