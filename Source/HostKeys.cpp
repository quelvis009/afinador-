// Reenvía teclas (p. ej. la barra espaciadora) a la ventana del DAW.
// Cuando el plugin tiene el foco del teclado, el DAW no recibe la tecla: aquí se la volvemos a enviar.
#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>

void forwardKeyToHost (void* nativeHandle, int virtualKey)
{
    HWND h = (HWND) nativeHandle;
    if (h == nullptr) return;

    HWND target = GetParent (h);
    if (target == nullptr) target = GetAncestor (h, GA_ROOT);
    if (target == nullptr || target == h) return;

    const UINT sc = MapVirtualKeyW ((UINT) virtualKey, MAPVK_VK_TO_VSC);
    PostMessageW (target, WM_KEYDOWN, (WPARAM) virtualKey, (LPARAM) (0x00000001u | (sc << 16)));
    PostMessageW (target, WM_KEYUP,   (WPARAM) virtualKey, (LPARAM) (0xC0000001u | (sc << 16)));
}
#else
void forwardKeyToHost (void*, int) {}
#endif
