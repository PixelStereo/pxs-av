// A stand-in for libvmx: fake_omt only checks that it was loaded first.
#if defined(_WIN32)
extern "C" __declspec(dllexport) int fake_vmx_marker() { return 1; }
#else
extern "C" __attribute__((visibility("default"))) int fake_vmx_marker() { return 1; }
#endif
