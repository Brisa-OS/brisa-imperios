/* pisca-x — ferramenta de diagnóstico (20/12): reproduz, sem gravar nada, o que a `captura` faz com o X.
 *   pisca-x janela N   mapeia e destrói N vezes uma janela override-redirect de tela cheia por 120 ms (o "flash")
 *   pisca-x le N       N vezes XGetImage da janela raiz (a leitura da captura), sem janela
 *   pisca-x tira N     N vezes uma janela pequena (200×100) no canto: cobre só parte da janela GL
 * Hipótese: uma janela GL de tela cheia em "page flip" (Present) vira cópia quando algo a cobre, e volta a flip quando
 * descobre; o lima travou (ppmmu page fault) em transições assim. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "uso: pisca-x janela|le|tira N\n"); return 2; }
    int n = atoi(argv[2]);
    Display *d = XOpenDisplay(NULL); if (!d) return 1;
    int scr = DefaultScreen(d); Window raiz = RootWindow(d, scr);
    int W = DisplayWidth(d, scr), H = DisplayHeight(d, scr);
    for (int k = 0; k < n; k++) {
        if (!strcmp(argv[1], "le")) { XImage *im = XGetImage(d, raiz, 0, 0, W, H, AllPlanes, ZPixmap); if (im) XDestroyImage(im); usleep(300000); continue; }
        int peq = !strcmp(argv[1], "tira");
        XSetWindowAttributes a = {0}; a.override_redirect = True; a.background_pixel = WhitePixel(d, scr);
        Window f = XCreateWindow(d, raiz, peq ? W - 200 : 0, peq ? H - 100 : 0, peq ? 200 : W, peq ? 100 : H, 0, CopyFromParent, InputOutput,
                                 CopyFromParent, CWOverrideRedirect | CWBackPixel, &a);
        XMapRaised(d, f); XFlush(d); usleep(120000); XDestroyWindow(d, f); XSync(d, False); usleep(300000);
    }
    XCloseDisplay(d);
    return 0;
}
