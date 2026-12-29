#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif
#ifndef WINVER
#define WINVER 0x0501
#endif

#define CLAY_IMPLEMENTATION
#include "../../third_party/clay/clay.h"
#include "../core/zl_extras.h"
#include "../core/zl_fs.h"
#include "../core/zl_migrator.h"
#include "../core/zl_mod_installer.h"
#include "../core/zl_mo3_compress.h"
#include "../core/zl_repo_auth.h"
#include "../core/zl_stage_win.h"
#include "../core/zl_ui_state.h"
#include "../core/zl_updater.h"
#include "../core/zl_validator.h"
#include "../core/zl_version.h"
#include "../core/zl_zc_installer.h"
#include "zc_brand_icons.h"
#include "zl_win_http.h"
#include "zl_win_inproc_patch.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WM_ZL_WORKER_DONE (WM_APP + 1)
#define WM_ZL_LOG_MSG     (WM_APP + 2)
#define WM_ZL_ASYNC_DONE  (WM_APP + 3)

#define ZL_CLIP_STACK_MAX 16

typedef struct {
    HWND      hwnd;
    HWND      modal_hwnd;
    int       modal_kind;
    char      modal_title[160];
    ZlUiState ui;
    uint8_t  *clay_mem;
    Clay_Context *main_clay_ctx;
    uint8_t  *modal_clay_mem;
    Clay_Context *modal_clay_ctx;
    HDC       measure_dc;
    HDC       mem_dc;
    HBITMAP   mem_bmp;
    void     *mem_bits;
    int       bmp_w;
    int       bmp_h;
    HFONT     fonts[5];
    HANDLE    font_res[4];
    float     mouse_x;
    float     mouse_y;
    bool      mouse_down;
    float     modal_mouse_x;
    float     modal_mouse_y;
    bool      modal_mouse_down;
    float     wheel_dy;
    bool      dirty;
    HANDLE    worker_thread;
    char      self_path[MAX_PATH];
    bool      should_exit_after_worker;
    ZlFeaturedEntry pending_feat_entry;
} ZlWinApp;

static ZlWinApp g_app;

static COLORREF clay_to_colorref(Clay_Color c) {
    return RGB((int)c.r, (int)c.g, (int)c.b);
}

static void load_rc_font(int res_id, int slot) {
    HRSRC hr = FindResourceA(NULL, MAKEINTRESOURCEA(res_id), RT_RCDATA);
    if (!hr) return;
    HGLOBAL hg = LoadResource(NULL, hr);
    if (!hg) return;
    DWORD sz = SizeofResource(NULL, hr);
    void *ptr = LockResource(hg);
    if (!ptr || sz == 0) return;
    DWORD cnt = 0;
    HANDLE h = AddFontMemResourceEx(ptr, sz, NULL, &cnt);
    if (h && slot >= 0 && slot < 4) g_app.font_res[slot] = h;
}

static void init_fonts(void) {
    load_rc_font(103, 0);
    load_rc_font(104, 1);
    load_rc_font(105, 2);
    load_rc_font(106, 3);

    g_app.fonts[0] = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Atkinson Hyperlegible");
    g_app.fonts[1] = CreateFontA(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Atkinson Hyperlegible");
    g_app.fonts[2] = CreateFontA(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        FIXED_PITCH | FF_MODERN, "JetBrains Mono");
    g_app.fonts[3] = CreateFontA(-12, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        FIXED_PITCH | FF_MODERN, "JetBrains Mono");
    g_app.fonts[4] = CreateFontA(-18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Atkinson Hyperlegible");

    for (int i = 0; i < 5; ++i) {
        if (!g_app.fonts[i]) {
            g_app.fonts[i] = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        }
    }
}

static bool is_system_dark_mode(void) {
    HKEY hKey = NULL;
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegOpenKeyExA(HKEY_CURRENT_USER,
                      "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        LONG rc = RegQueryValueExA(hKey, "AppsUseLightTheme", NULL, NULL, (LPBYTE)&value, &size);
        RegCloseKey(hKey);
        if (rc == ERROR_SUCCESS) {
            return (value == 0);
        }
    }
    return true;
}

static void update_titlebar_theme(HWND hwnd, bool is_dark) {
    typedef HRESULT (WINAPI *PFN_DwmSet)(HWND, DWORD, LPCVOID, DWORD);
    static HMODULE s_hDwm = NULL;
    static PFN_DwmSet s_pfn = NULL;
    static bool s_tried_dwm = false;
    if (!s_tried_dwm) {
        s_tried_dwm = true;
        s_hDwm = LoadLibraryA("dwmapi.dll");
        if (s_hDwm) {
            s_pfn = (PFN_DwmSet)GetProcAddress(s_hDwm, "DwmSetWindowAttribute");
        }
    }
    if (s_pfn) {
        BOOL val = is_dark ? TRUE : FALSE;
        s_pfn(hwnd, 20u, &val, sizeof(val));
        s_pfn(hwnd, 19u, &val, sizeof(val));
    }
}

static Clay_Dimensions measure_clay_text(Clay_StringSlice text, Clay_TextElementConfig *cfg, void *ud) {
    (void)ud;
    Clay_Dimensions dims = { 0.0f, 16.0f };
    if (!g_app.measure_dc || !text.chars || text.length <= 0) return dims;
    uint16_t fid = (cfg && cfg->fontId < 5) ? cfg->fontId : 0;
    HFONT old_f = (HFONT)SelectObject(g_app.measure_dc, g_app.fonts[fid]);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32A(g_app.measure_dc, text.chars, (int)text.length, &sz);
    SelectObject(g_app.measure_dc, old_f);
    dims.width = (float)sz.cx;
    dims.height = (float)sz.cy;
    return dims;
}

static void handle_clay_err(Clay_ErrorData err) {
    (void)err;
}

static void ensure_backbuffer(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (g_app.mem_dc && g_app.bmp_w == w && g_app.bmp_h == h) return;
    if (g_app.mem_bmp) {
        DeleteObject(g_app.mem_bmp);
        g_app.mem_bmp = NULL;
        g_app.mem_bits = NULL;
    }
    if (!g_app.mem_dc) {
        HDC scr = GetDC(NULL);
        g_app.mem_dc = CreateCompatibleDC(scr);
        ReleaseDC(NULL, scr);
    }
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    g_app.mem_bmp = CreateDIBSection(g_app.mem_dc, &bmi, DIB_RGB_COLORS, &g_app.mem_bits, NULL, 0);
    if (g_app.mem_bmp) {
        SelectObject(g_app.mem_dc, g_app.mem_bmp);
        g_app.bmp_w = w;
        g_app.bmp_h = h;
    }
}

static void render_clay_to_dib(int w, int h, bool pointer_down_state, bool is_modal) {
    ensure_backbuffer(w, h);
    if (!g_app.mem_dc) return;

    Clay_Context *ctx = (is_modal && g_app.modal_clay_ctx) ? g_app.modal_clay_ctx : g_app.main_clay_ctx;
    if (ctx) Clay_SetCurrentContext(ctx);

    float mx = is_modal ? g_app.modal_mouse_x : (g_app.modal_hwnd ? -1.0f : g_app.mouse_x);
    float my = is_modal ? g_app.modal_mouse_y : (g_app.modal_hwnd ? -1.0f : g_app.mouse_y);

    Clay_SetLayoutDimensions((Clay_Dimensions){ (float)w, (float)h });
    Clay_SetPointerState((Clay_Vector2){ mx, my }, pointer_down_state);
    Clay_UpdateScrollContainers(false, (Clay_Vector2){ 0.0f, 0.0f }, 0.016f);

    Clay_BeginLayout();
    if (is_modal) {
        zl_ui_build_modal_clay_tree(&g_app.ui, (float)w, (float)h, mx, my, pointer_down_state, g_app.wheel_dy);
    } else {
        zl_ui_build_clay_tree(&g_app.ui, (float)w, (float)h, mx, my, pointer_down_state, g_app.wheel_dy);
    }
    Clay_RenderCommandArray cmds = Clay_EndLayout(0.016f);
    if (!is_modal) {
        if (zl_ui_sync_scroll_metrics(&g_app.ui)) {
            g_app.dirty = true;
            if (g_app.hwnd) InvalidateRect(g_app.hwnd, NULL, FALSE);
        }
    }

    const ZlThemePalette *pal = zl_ui_palette_for(&g_app.ui);
    uint32_t bg_hex = is_modal ? pal->bar_bg : pal->workspace_bg;
    RECT full_rc = { 0, 0, w, h };
    HBRUSH bg_br = CreateSolidBrush(RGB((bg_hex >> 24) & 0xFF, (bg_hex >> 16) & 0xFF, (bg_hex >> 8) & 0xFF));
    FillRect(g_app.mem_dc, &full_rc, bg_br);
    DeleteObject(bg_br);

    int clip_stack[ZL_CLIP_STACK_MAX];
    int clip_depth = 0;

    for (int32_t i = 0; i < cmds.length; ++i) {
        Clay_RenderCommand *cmd = Clay_RenderCommandArray_Get(&cmds, i);
        RECT rc = {
            (LONG)cmd->boundingBox.x,
            (LONG)cmd->boundingBox.y,
            (LONG)(cmd->boundingBox.x + cmd->boundingBox.width),
            (LONG)(cmd->boundingBox.y + cmd->boundingBox.height)
        };

        switch (cmd->commandType) {
            case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
                Clay_RectangleRenderData *rd = &cmd->renderData.rectangle;
                if (rd->backgroundColor.a < 1.0f) break;
                HBRUSH br = CreateSolidBrush(clay_to_colorref(rd->backgroundColor));
                float r = rd->cornerRadius.topLeft;
                if (r > 0.5f) {
                    int rad = (int)(r * 2.0f);
                    HPEN pen = CreatePen(PS_SOLID, 1, clay_to_colorref(rd->backgroundColor));
                    HBRUSH ob = (HBRUSH)SelectObject(g_app.mem_dc, br);
                    HPEN op = (HPEN)SelectObject(g_app.mem_dc, pen);
                    RoundRect(g_app.mem_dc, rc.left, rc.top, rc.right, rc.bottom, rad, rad);
                    SelectObject(g_app.mem_dc, ob);
                    SelectObject(g_app.mem_dc, op);
                    DeleteObject(pen);
                } else {
                    FillRect(g_app.mem_dc, &rc, br);
                }
                DeleteObject(br);
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_BORDER: {
                Clay_BorderRenderData *bd = &cmd->renderData.border;
                COLORREF col = clay_to_colorref(bd->color);
                if (bd->width.top > 0 && bd->width.bottom > 0 && bd->width.left > 0 && bd->width.right > 0) {
                    HPEN pen = CreatePen(PS_SOLID, 1, col);
                    HPEN op = (HPEN)SelectObject(g_app.mem_dc, pen);
                    HBRUSH ob = (HBRUSH)SelectObject(g_app.mem_dc, GetStockObject(NULL_BRUSH));
                    int rad = (int)(bd->cornerRadius.topLeft * 2.0f);
                    if (rad > 1) RoundRect(g_app.mem_dc, rc.left, rc.top, rc.right, rc.bottom, rad, rad);
                    else Rectangle(g_app.mem_dc, rc.left, rc.top, rc.right, rc.bottom);
                    SelectObject(g_app.mem_dc, ob);
                    SelectObject(g_app.mem_dc, op);
                    DeleteObject(pen);
                } else {
                    HPEN pen = CreatePen(PS_SOLID, 1, col);
                    HPEN op = (HPEN)SelectObject(g_app.mem_dc, pen);
                    if (bd->width.top > 0) { MoveToEx(g_app.mem_dc, rc.left, rc.top, NULL); LineTo(g_app.mem_dc, rc.right, rc.top); }
                    if (bd->width.bottom > 0) { MoveToEx(g_app.mem_dc, rc.left, rc.bottom - 1, NULL); LineTo(g_app.mem_dc, rc.right, rc.bottom - 1); }
                    if (bd->width.left > 0) { MoveToEx(g_app.mem_dc, rc.left, rc.top, NULL); LineTo(g_app.mem_dc, rc.left, rc.bottom); }
                    if (bd->width.right > 0) { MoveToEx(g_app.mem_dc, rc.right - 1, rc.top, NULL); LineTo(g_app.mem_dc, rc.right - 1, rc.bottom); }
                    SelectObject(g_app.mem_dc, op);
                    DeleteObject(pen);
                }
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_TEXT: {
                Clay_TextRenderData *td = &cmd->renderData.text;
                if (!td->stringContents.chars || td->stringContents.length <= 0) break;
                uint16_t fid = (td->fontId < 5) ? td->fontId : 0;
                SetBkMode(g_app.mem_dc, TRANSPARENT);
                SetTextColor(g_app.mem_dc, clay_to_colorref(td->textColor));
                HFONT old_f = (HFONT)SelectObject(g_app.mem_dc, g_app.fonts[fid]);
                DrawTextA(g_app.mem_dc, td->stringContents.chars, (int)td->stringContents.length,
                          &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(g_app.mem_dc, old_f);
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_CUSTOM: {
                Clay_CustomRenderData *cd = &cmd->renderData.custom;
                uintptr_t tag = (uintptr_t)cd->customData;
                float bw = (float)(rc.right - rc.left);
                float bh = (float)(rc.bottom - rc.top);
                if (tag == 7 || tag == 10 || tag == 17 || tag == 18) {
                    int cx = (rc.left + rc.right) / 2;
                    int cy = (rc.top + rc.bottom) / 2;
                    POINT pts[3] = { { cx - 4, cy - 2 }, { cx + 4, cy - 2 }, { cx, cy + 3 } };
                    COLORREF cc = (tag == 17) ? RGB(255, 255, 255) : (tag == 18) ? RGB(0, 0, 0) : (tag == 10) ? RGB(85, 92, 105) : RGB(160, 168, 182);
                    HBRUSH br = CreateSolidBrush(cc);
                    HPEN pn = CreatePen(PS_SOLID, 1, cc);
                    HBRUSH ob = (HBRUSH)SelectObject(g_app.mem_dc, br);
                    HPEN op = (HPEN)SelectObject(g_app.mem_dc, pn);
                    Polygon(g_app.mem_dc, pts, 3);
                    SelectObject(g_app.mem_dc, ob);
                    SelectObject(g_app.mem_dc, op);
                    DeleteObject(br);
                    DeleteObject(pn);
                } else if (tag >= 13 && tag <= 16) {
                    int cx = (rc.left + rc.right) / 2;
                    int cy = (rc.top + rc.bottom) / 2;
                    POINT pts[3] = { { cx - 2, cy - 4 }, { cx + 3, cy }, { cx - 2, cy + 4 } };
                    COLORREF cc = (tag == 15) ? RGB(255, 255, 255) : (tag == 16) ? RGB(0, 0, 0) : (tag == 14) ? RGB(135, 140, 150) : RGB(138, 140, 148);
                    HBRUSH br = CreateSolidBrush(cc);
                    HPEN pn = CreatePen(PS_SOLID, 1, cc);
                    HBRUSH ob = (HBRUSH)SelectObject(g_app.mem_dc, br);
                    HPEN op = (HPEN)SelectObject(g_app.mem_dc, pn);
                    Polygon(g_app.mem_dc, pts, 3);
                    SelectObject(g_app.mem_dc, ob);
                    SelectObject(g_app.mem_dc, op);
                    DeleteObject(br);
                    DeleteObject(pn);
                } else if (tag == 3 || tag == 4 || tag == 5) {
                    int iw = rc.right - rc.left;
                    int ih = rc.bottom - rc.top;
                    if (iw > 0 && ih > 0 && iw <= 64 && ih <= 64) {
                        uint8_t rgba[64 * 64 * 4];
                        uint32_t bgra[64 * 64];
                        int sz = (iw < ih) ? iw : ih;
                        if (tag == 4) zc_brand_render_gitlab_rgba(rgba, sz);
                        else if (tag == 5) zc_brand_render_github_rgba(rgba, sz, 36, 41, 47);
                        else zc_brand_render_github_rgba(rgba, sz, 240, 244, 250);
                        COLORREF bgc = RGB((pal->card_bg >> 24) & 0xFF, (pal->card_bg >> 16) & 0xFF, (pal->card_bg >> 8) & 0xFF);
                        zc_brand_blend_over_bgra(bgra, rgba, sz, sz, (uint32_t)bgc);
                        BITMAPINFO bmi;
                        memset(&bmi, 0, sizeof(bmi));
                        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                        bmi.bmiHeader.biWidth = sz;
                        bmi.bmiHeader.biHeight = -sz;
                        bmi.bmiHeader.biPlanes = 1;
                        bmi.bmiHeader.biBitCount = 32;
                        bmi.bmiHeader.biCompression = BI_RGB;
                        SetDIBitsToDevice(g_app.mem_dc, rc.left + (iw - sz) / 2, rc.top + (ih - sz) / 2,
                                          (DWORD)sz, (DWORD)sz, 0, 0, 0, (UINT)sz, bgra, &bmi, DIB_RGB_COLORS);
                    }
                } else if (tag == 6) {
                    int iw = rc.right - rc.left;
                    int ih = rc.bottom - rc.top;
                    if (iw > 0 && ih > 0) {
                        HICON hIco = (HICON)LoadImageA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(101), IMAGE_ICON, iw, ih, 0);
                        if (hIco) {
                            DrawIconEx(g_app.mem_dc, rc.left, rc.top, hIco, iw, ih, 0, NULL, DI_NORMAL);
                            DestroyIcon(hIco);
                        }
                    }
                } else if (tag == 1 || tag == 8 || tag == 9 || tag == 11 || tag == 12) {
                    COLORREF cc = (tag == 11) ? RGB(90, 205, 255) : (tag == 12) ? RGB(0, 102, 204)
                                : (tag == 8) ? RGB(110, 120, 136) : (tag == 9) ? RGB(150, 158, 170)
                                : RGB(255, 255, 255);
                    HPEN pn = CreatePen(PS_SOLID, 2, cc);
                    HPEN op = (HPEN)SelectObject(g_app.mem_dc, pn);
                    int x1 = rc.left + (int)(bw * 0.22f), y1 = rc.top + (int)(bh * 0.54f);
                    int x2 = rc.left + (int)(bw * 0.43f), y2 = rc.top + (int)(bh * 0.76f);
                    int x3 = rc.left + (int)(bw * 0.80f), y3 = rc.top + (int)(bh * 0.26f);
                    MoveToEx(g_app.mem_dc, x1, y1, NULL);
                    LineTo(g_app.mem_dc, x2, y2);
                    LineTo(g_app.mem_dc, x3, y3);
                    SelectObject(g_app.mem_dc, op);
                    DeleteObject(pn);
                }
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START: {
                if (clip_depth < ZL_CLIP_STACK_MAX) {
                    clip_stack[clip_depth++] = SaveDC(g_app.mem_dc);
                    IntersectClipRect(g_app.mem_dc, rc.left, rc.top, rc.right, rc.bottom);
                }
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END: {
                if (clip_depth > 0) {
                    RestoreDC(g_app.mem_dc, clip_stack[--clip_depth]);
                }
                break;
            }
            default:
                break;
        }
    }
    while (clip_depth > 0) {
        RestoreDC(g_app.mem_dc, clip_stack[--clip_depth]);
    }
}

/* Native Windows Folder Picker: 1:1 ZuCompleluxe COM IFileOpenDialog (FOS_PICKFOLDERS, 0 Vista static deps) + XP SHBrowseForFolderA fallback */
static int CALLBACK browse_cb(HWND hwnd, UINT uMsg, LPARAM lParam, LPARAM lpData) {
    (void)lParam;
    if (uMsg == BFFM_INITIALIZED && lpData) {
        SendMessageA(hwnd, BFFM_SETSELECTIONA, TRUE, lpData);
    }
    return 0;
}

static bool pick_folder_dialog(HWND owner, const char *title, const char *init_dir, char *out_path, size_t cap) {
    if (!out_path || cap == 0) return false;
    out_path[0] = '\0';

    static const GUID s_CLSID_FileOpenDialog = { 0xdc1c5a9c, 0xe88a, 0x4dde, { 0xa5, 0xa1, 0x60, 0xf8, 0x2a, 0x20, 0xae, 0xf7 } };
    static const GUID s_IID_IFileOpenDialog  = { 0xd57c7288, 0xd4ad, 0x4768, { 0xbe, 0x02, 0x9d, 0x96, 0x95, 0x32, 0xd9, 0x60 } };
    static const GUID s_IID_IShellItem       = { 0x43826d1e, 0xe718, 0x42ee, { 0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe } };

    enum {
        ZL_FOS_PICKFOLDERS     = 0x20,
        ZL_FOS_FORCEFILESYSTEM = 0x40,
        ZL_FOS_PATHMUSTEXIST   = 0x800,
        ZL_SIGDN_FILESYSPATH   = (int)0x80058000u
    };

    typedef struct ZL_IShellItem ZL_IShellItem;
    typedef struct ZL_IShellItemVtbl {
        HRESULT (STDMETHODCALLTYPE *QueryInterface)(ZL_IShellItem *This, REFIID riid, void **ppvObject);
        ULONG   (STDMETHODCALLTYPE *AddRef)(ZL_IShellItem *This);
        ULONG   (STDMETHODCALLTYPE *Release)(ZL_IShellItem *This);
        void   *BindToHandler;
        void   *GetParent;
        HRESULT (STDMETHODCALLTYPE *GetDisplayName)(ZL_IShellItem *This, int sigdnName, LPWSTR *ppszName);
        void   *GetAttributes;
        void   *Compare;
    } ZL_IShellItemVtbl;
    struct ZL_IShellItem { const ZL_IShellItemVtbl *lpVtbl; };

    typedef struct ZL_IFileOpenDialog ZL_IFileOpenDialog;
    typedef struct ZL_IFileOpenDialogVtbl {
        HRESULT (STDMETHODCALLTYPE *QueryInterface)(ZL_IFileOpenDialog *This, REFIID riid, void **ppvObject);
        ULONG   (STDMETHODCALLTYPE *AddRef)(ZL_IFileOpenDialog *This);
        ULONG   (STDMETHODCALLTYPE *Release)(ZL_IFileOpenDialog *This);
        HRESULT (STDMETHODCALLTYPE *Show)(ZL_IFileOpenDialog *This, HWND hwndOwner);
        void   *SetFileTypes;
        void   *SetFileTypeIndex;
        void   *GetFileTypeIndex;
        void   *Advise;
        void   *Unadvise;
        HRESULT (STDMETHODCALLTYPE *SetOptions)(ZL_IFileOpenDialog *This, DWORD fos);
        HRESULT (STDMETHODCALLTYPE *GetOptions)(ZL_IFileOpenDialog *This, DWORD *pfos);
        void   *SetDefaultFolder;
        HRESULT (STDMETHODCALLTYPE *SetFolder)(ZL_IFileOpenDialog *This, ZL_IShellItem *psi);
        void   *GetFolder;
        void   *GetCurrentSelection;
        void   *SetFileName;
        void   *GetFileName;
        HRESULT (STDMETHODCALLTYPE *SetTitle)(ZL_IFileOpenDialog *This, LPCWSTR pszTitle);
        HRESULT (STDMETHODCALLTYPE *SetOkButtonLabel)(ZL_IFileOpenDialog *This, LPCWSTR pszText);
        void   *SetFileNameLabel;
        HRESULT (STDMETHODCALLTYPE *GetResult)(ZL_IFileOpenDialog *This, ZL_IShellItem **ppsi);
    } ZL_IFileOpenDialogVtbl;
    struct ZL_IFileOpenDialog { const ZL_IFileOpenDialogVtbl *lpVtbl; };

    HRESULT hr_co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ZL_IFileOpenDialog *pfd = NULL;
    HRESULT hr = CoCreateInstance(&s_CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &s_IID_IFileOpenDialog, (void **)&pfd);
    bool picked = false;

    if (SUCCEEDED(hr) && pfd) {
        DWORD dwFlags = 0;
        pfd->lpVtbl->GetOptions(pfd, &dwFlags);
        pfd->lpVtbl->SetOptions(pfd, dwFlags | ZL_FOS_PICKFOLDERS | ZL_FOS_FORCEFILESYSTEM | ZL_FOS_PATHMUSTEXIST);
        if (title && title[0]) {
            wchar_t wtitle[256];
            MultiByteToWideChar(CP_ACP, 0, title, -1, wtitle, 256);
            pfd->lpVtbl->SetTitle(pfd, wtitle);
        }
        pfd->lpVtbl->SetOkButtonLabel(pfd, L"Select Folder");

        if (init_dir && init_dir[0]) {
            typedef HRESULT (WINAPI *PFN_SHCreateItemFromParsingName)(PCWSTR, void *, const GUID *, void **);
            HMODULE hShell = GetModuleHandleA("shell32.dll");
            if (hShell) {
                PFN_SHCreateItemFromParsingName pfnSHCreate =
                    (PFN_SHCreateItemFromParsingName)GetProcAddress(hShell, "SHCreateItemFromParsingName");
                if (pfnSHCreate) {
                    wchar_t winit[MAX_PATH];
                    MultiByteToWideChar(CP_ACP, 0, init_dir, -1, winit, MAX_PATH);
                    ZL_IShellItem *psi_folder = NULL;
                    if (SUCCEEDED(pfnSHCreate(winit, NULL, &s_IID_IShellItem, (void **)&psi_folder)) && psi_folder) {
                        pfd->lpVtbl->SetFolder(pfd, psi_folder);
                        psi_folder->lpVtbl->Release(psi_folder);
                    }
                }
            }
        }

        hr = pfd->lpVtbl->Show(pfd, owner);
        if (SUCCEEDED(hr)) {
            ZL_IShellItem *psi = NULL;
            hr = pfd->lpVtbl->GetResult(pfd, &psi);
            if (SUCCEEDED(hr) && psi) {
                PWSTR pszPath = NULL;
                hr = psi->lpVtbl->GetDisplayName(psi, ZL_SIGDN_FILESYSPATH, &pszPath);
                if (SUCCEEDED(hr) && pszPath) {
                    WideCharToMultiByte(CP_ACP, 0, pszPath, -1, out_path, (int)cap, NULL, NULL);
                    CoTaskMemFree(pszPath);
                    picked = (out_path[0] != '\0');
                }
                psi->lpVtbl->Release(psi);
            }
        }
        pfd->lpVtbl->Release(pfd);
    }

    if (!picked && hr != (HRESULT)0x800704C7 && hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        BROWSEINFOA bi;
        memset(&bi, 0, sizeof(bi));
        bi.hwndOwner = owner;
        bi.lpszTitle = title;
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
        bi.lpfn = browse_cb;
        bi.lParam = (LPARAM)(init_dir && init_dir[0] ? init_dir : NULL);

        LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
        if (pidl) {
            char buf[MAX_PATH] = { 0 };
            if (SHGetPathFromIDListA(pidl, buf)) {
                snprintf(out_path, cap, "%s", buf);
                picked = (out_path[0] != '\0');
            }
            CoTaskMemFree(pidl);
        }
    }

    if (SUCCEEDED(hr_co)) CoUninitialize();
    return picked;
}

static bool pick_file_dialog(HWND owner, const char *filter, const char *title, char *out_path, size_t cap) {
    char buf[MAX_PATH] = { 0 };
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = sizeof(buf);
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        snprintf(out_path, cap, "%s", buf);
        return true;
    }
    return false;
}

static void win_log_forward(const char *msg, void *ctx) {
    (void)ctx;
    char *copy = _strdup(msg ? msg : "");
    if (copy && g_app.hwnd) {
        PostMessageA(g_app.hwnd, WM_ZL_LOG_MSG, 0, (LPARAM)copy);
    } else {
        free(copy);
    }
}

static HANDLE g_game_proc = NULL;

static bool win_spawn_and_wait(const char *exe_path, const char *params, const char *work_dir, DWORD *out_exit_code, bool track_game) {
    if (out_exit_code) *out_exit_code = 1;
    char cmd_line[ZL_PATH_MAX * 2 + 32];
    if (params && params[0]) {
        snprintf(cmd_line, sizeof(cmd_line), "\"%s\" %s", exe_path, params);
    } else {
        snprintf(cmd_line, sizeof(cmd_line), "\"%s\"", exe_path);
    }
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(exe_path, cmd_line, NULL, NULL, FALSE, 0, NULL,
                        (work_dir && work_dir[0]) ? work_dir : NULL, &si, &pi)) {
        return false;
    }
    if (track_game) {
        g_game_proc = pi.hProcess;
        g_app.ui.game_running = true;
        if (g_app.hwnd) InvalidateRect(g_app.hwnd, NULL, FALSE);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    if (track_game) {
        g_game_proc = NULL;
        g_app.ui.game_running = false;
        if (g_app.hwnd) InvalidateRect(g_app.hwnd, NULL, FALSE);
    }
    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code) && out_exit_code) {
        *out_exit_code = code;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

static bool win_run_zc_patcher(const char *pkg_or_exe_path, const char *assets_dir, const char *stage_dir,
                               const ZlZcInstallOpts *opts, zl_log_fn logger, void *log_ctx) {
    if (opts && opts->is_zuluxer) {
        if (!pkg_or_exe_path || !pkg_or_exe_path[0]) {
            if (logger) logger("[ERROR] ZuLuxer executable path is empty.", log_ctx);
            return false;
        }
        char params[ZL_PATH_MAX * 2 + 128];
        snprintf(params, sizeof(params), "--cli %s --luxor-dir \"%s\" \"%s\"",
                 opts->full_game ? "--full-game" : "--patch-only",
                 opts->luxor_path, stage_dir);
        DWORD exit_code = 1;
        if (!win_spawn_and_wait(pkg_or_exe_path, params, stage_dir, &exit_code, false) || exit_code != 0) {
            if (logger) logger("[ERROR] ZuLuxer CLI patcher returned failure.", log_ctx);
            return false;
        }
        return true;
    }
    (void)pkg_or_exe_path;
    return zl_win_inproc_patch_stage(assets_dir, stage_dir, opts, logger, log_ctx);
}

typedef enum {
    WORK_NONE = 0,
    WORK_SETUP_SEPARATE,
    WORK_INSTALL_ZC,
    WORK_INSTALL_ZULUXER,
    WORK_LAUNCH_GAME,
    WORK_UPD_LAUNCHER,
    WORK_UPD_ZC,
    WORK_UPD_ALL,
    WORK_DL_ZUPATHER,
    WORK_INSTALL_FEATURED,
    WORK_COMPRESS_MO3
} ZlWorkKind;

typedef enum {
    ASYNC_VERIFY_AUTH = 1,
    ASYNC_CHECK_UPDATES = 2,
    ASYNC_CHECK_ZUPATHER = 3,
    ASYNC_REFRESH_CATALOG = 4
} ZlAsyncKind;

typedef struct {
    int  kind;
    int  prov;
    bool ok;
    char status[160];
    char detail[256];
    ZlRepoAuth          auth_copy;
    ZlUpdateCheckResult upd_copy;
    ZlZuPatherInfo      zp_copy;
    ZlFeaturedCatalog   feat_copy;
} ZlWinAsyncResult;

static DWORD WINAPI async_task_proc(LPVOID param) {
    ZlWinAsyncResult *res = (ZlWinAsyncResult *)param;
    if (!res) return 0;
    const ZlHttpTransport *http = zl_win_http_transport();
    if (res->kind == ASYNC_VERIFY_AUTH) {
        res->ok = zl_repo_auth_verify(&res->auth_copy, res->prov,
                                      g_app.ui.repo_token_input[0] ? g_app.ui.repo_token_input : NULL,
                                      http, res->status, sizeof(res->status), res->detail, sizeof(res->detail));
    } else if (res->kind == ASYNC_CHECK_UPDATES) {
        zl_check_all_updates(g_app.ui.game_root, &res->auth_copy, http, &res->upd_copy);
        res->ok = true;
    } else if (res->kind == ASYNC_CHECK_ZUPATHER) {
        zl_check_zupather(g_app.ui.game_root, &res->auth_copy, http, &res->zp_copy);
        res->ok = true;
    } else if (res->kind == ASYNC_REFRESH_CATALOG) {
        res->ok = zl_featured_fetch_online(g_app.ui.game_root, http, &res->feat_copy);
    }
    if (g_app.hwnd) {
        PostMessageA(g_app.hwnd, WM_ZL_ASYNC_DONE, 0, (LPARAM)res);
    } else {
        free(res);
    }
    return 0;
}

static void start_async_task(ZlAsyncKind kind, int prov) {
    ZlWinAsyncResult *arg = (ZlWinAsyncResult *)calloc(1, sizeof(ZlWinAsyncResult));
    if (!arg) return;
    arg->kind = (int)kind;
    arg->prov = prov;
    arg->auth_copy = g_app.ui.auth;
    HANDLE h = CreateThread(NULL, 0, async_task_proc, arg, 0, NULL);
    if (h) CloseHandle(h);
    else free(arg);
}

static DWORD WINAPI worker_proc(LPVOID param) {
    ZlWorkKind kind = (ZlWorkKind)(uintptr_t)param;
    bool ok = false;
    g_app.should_exit_after_worker = false;

    if (kind == WORK_SETUP_SEPARATE) {
        ok = zl_migrate_root_to_extras(g_app.ui.game_root, NULL, NULL, win_log_forward, NULL);
    } else if (kind == WORK_INSTALL_ZC) {
        ZlZcPlatformHooks hooks = {
            .http_get = zl_win_http_get,
            .http_download = zl_win_http_download,
            .run_patcher = win_run_zc_patcher,
            .http = zl_win_http_transport(),
            .auth = &g_app.ui.auth,
            .ctx = NULL
        };
        ok = zl_install_zucompleluxe(g_app.ui.game_root, &g_app.ui.zc_opts, &hooks, win_log_forward, NULL);
    } else if (kind == WORK_INSTALL_ZULUXER) {
        ZlZcPlatformHooks hooks = {
            .http_get = zl_win_http_get,
            .http_download = zl_win_http_download,
            .run_patcher = win_run_zc_patcher,
            .http = zl_win_http_transport(),
            .auth = &g_app.ui.auth,
            .ctx = NULL
        };
        ok = zl_install_zuluxer(g_app.ui.game_root, &g_app.ui.zlx_opts, &hooks, win_log_forward, NULL);
    } else if (kind == WORK_LAUNCH_GAME) {
        ZlLaunchPlan plan;
        if (zl_prepare_launch_plan(g_app.ui.game_root, &g_app.ui.report, &g_app.ui.cfg, &plan, win_log_forward, NULL)) {
            char exe_full[ZL_PATH_MAX];
            zl_path_join(exe_full, sizeof(exe_full), plan.runtime_dir, plan.exe_rel);
            win_log_forward("[LAUNCH] Starting game session...", NULL);
            if (win_spawn_and_wait(exe_full, NULL, plan.runtime_dir, NULL, true)) {
                ok = true;
            } else {
                win_log_forward("[ERROR] Failed launching Zuma executable.", NULL);
            }
            zl_finish_launch_plan(&plan, win_log_forward, NULL);
        }
    } else if (kind == WORK_UPD_LAUNCHER) {
        bool exit_req = false;
        ok = zl_apply_launcher_self_update(&g_app.ui.updates.launcher, &g_app.ui.auth,
                                           zl_win_http_transport(), g_app.self_path,
                                           win_log_forward, NULL, &exit_req);
        g_app.should_exit_after_worker = exit_req;
    } else if (kind == WORK_UPD_ZC) {
        ZlZcPlatformHooks hooks = {
            .http_get = zl_win_http_get,
            .http_download = zl_win_http_download,
            .run_patcher = win_run_zc_patcher,
            .http = zl_win_http_transport(),
            .auth = &g_app.ui.auth,
            .ctx = NULL
        };
        ok = zl_apply_zucompleluxe_update(g_app.ui.game_root, &g_app.ui.updates, &g_app.ui.auth, &hooks, win_log_forward, NULL);
    } else if (kind == WORK_UPD_ALL) {
        ZlZcPlatformHooks hooks = {
            .http_get = zl_win_http_get,
            .http_download = zl_win_http_download,
            .run_patcher = win_run_zc_patcher,
            .http = zl_win_http_transport(),
            .auth = &g_app.ui.auth,
            .ctx = NULL
        };
        bool zc_ok = zl_apply_zucompleluxe_update(g_app.ui.game_root, &g_app.ui.updates, &g_app.ui.auth, &hooks, win_log_forward, NULL);
        bool exit_req = false;
        bool zl_ok = zl_apply_launcher_self_update(&g_app.ui.updates.launcher, &g_app.ui.auth,
                                                   zl_win_http_transport(), g_app.self_path,
                                                   win_log_forward, NULL, &exit_req);
        g_app.should_exit_after_worker = exit_req;
        ok = zc_ok && zl_ok;
    } else if (kind == WORK_DL_ZUPATHER) {
        ok = zl_download_zupather(g_app.ui.game_root, &g_app.ui.zupather, &g_app.ui.auth,
                                  zl_win_http_transport(), win_log_forward, NULL);
    } else if (kind == WORK_COMPRESS_MO3) {
        char mod_base[ZL_PATH_MAX], mod_dir[ZL_PATH_MAX], mo3_p[ZL_PATH_MAX];
        zl_path_join(mod_base, sizeof(mod_base), g_app.ui.game_root, ZL_MODS_REL);
        zl_path_join(mod_dir, sizeof(mod_dir), mod_base, g_app.ui.compress_mod_name);
        if (!zl_resolve_ci_file(mod_dir, "music/zuma.mo3", mo3_p, sizeof(mo3_p))) {
            win_log_forward("[INFO] No music/zuma.mo3 found in this mod.", NULL);
            ok = false;
        } else {
            ZlMo3CompressStats cs;
            ok = zl_mo3_compress_file_in_place(mo3_p, &cs, win_log_forward, NULL);
            if (ok && cs.already_compressed) {
                win_log_forward("[INFO] music/zuma.mo3 is already compressed.", NULL);
            } else if (ok && cs.samples_compressed == 0) {
                win_log_forward("[INFO] music/zuma.mo3 could not be reduced further.", NULL);
            }
        }
    } else if (kind == WORK_INSTALL_FEATURED) {
        ZlZcPlatformHooks hooks = {
            .http_get = zl_win_http_get,
            .http_download = zl_win_http_download,
            .run_patcher = win_run_zc_patcher,
            .http = zl_win_http_transport(),
            .auth = &g_app.ui.auth,
            .ctx = NULL
        };
        ok = zl_featured_install_entry(g_app.ui.game_root, &g_app.pending_feat_entry, &g_app.ui.auth,
                                       zl_win_http_transport(), &hooks, win_log_forward, NULL);
    }

    if (g_app.hwnd) {
        PostMessageA(g_app.hwnd, WM_ZL_WORKER_DONE, (WPARAM)kind, (LPARAM)(ok ? 1 : 0));
    }
    return 0;
}

static void sync_modal_window_win32(HWND main_hwnd);
static void process_pending_ui_action(HWND hwnd);

static void start_worker(ZlWorkKind kind, const char *title) {
    if (g_app.ui.busy) return;
    g_app.ui.busy = true;
    snprintf(g_app.ui.busy_title, sizeof(g_app.ui.busy_title), "%s", title);
    g_app.ui.modal = ZL_MODAL_NONE;
    sync_modal_window_win32(g_app.hwnd);
    g_app.dirty = true;
    InvalidateRect(g_app.hwnd, NULL, FALSE);
    g_app.worker_thread = CreateThread(NULL, 0, worker_proc, (LPVOID)(uintptr_t)kind, 0, NULL);
}

static void dispatch_win32_click(HWND hwnd, int rw, int rh, float mx, float my, bool is_modal) {
    Clay_Context *ctx = (is_modal && g_app.modal_clay_ctx) ? g_app.modal_clay_ctx : g_app.main_clay_ctx;
    if (ctx) Clay_SetCurrentContext(ctx);
    Clay_SetLayoutDimensions((Clay_Dimensions){ (float)rw, (float)rh });
    Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
    Clay_SetPointerState((Clay_Vector2){ -1.0f, -1.0f }, false);
    Clay_SetPointerState((Clay_Vector2){ mx, my }, true);
    render_clay_to_dib(rw, rh, true, is_modal);
    process_pending_ui_action(hwnd);
    sync_modal_window_win32(g_app.hwnd ? g_app.hwnd : hwnd);
}

static LRESULT CALLBACK ModalWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            update_titlebar_theme(hwnd, zl_ui_is_dark(&g_app.ui));
            return 0;
        case WM_CLOSE:
            zl_ui_close_modal(&g_app.ui);
            sync_modal_window_win32(g_app.hwnd);
            return 0;
        case WM_MOUSEMOVE:
            g_app.modal_mouse_x = (float)GET_X_LPARAM(lParam);
            g_app.modal_mouse_y = (float)GET_Y_LPARAM(lParam);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
            g_app.modal_mouse_x = (float)GET_X_LPARAM(lParam);
            g_app.modal_mouse_y = (float)GET_Y_LPARAM(lParam);
            g_app.modal_mouse_down = true;
            {
                RECT rc;
                GetClientRect(hwnd, &rc);
                dispatch_win32_click(hwnd, rc.right - rc.left, rc.bottom - rc.top,
                                     g_app.modal_mouse_x, g_app.modal_mouse_y, true);
            }
            if (g_app.hwnd) InvalidateRect(g_app.hwnd, NULL, FALSE);
            if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONUP:
            g_app.modal_mouse_down = false;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_MOUSEWHEEL: {
            RECT rc;
            GetClientRect(hwnd, &rc);
            float dy = (float)GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f;
            if (g_app.modal_clay_ctx) Clay_SetCurrentContext(g_app.modal_clay_ctx);
            zl_ui_handle_scroll(&g_app.ui, (float)(rc.right - rc.left), (float)(rc.bottom - rc.top), g_app.modal_mouse_x, dy);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_CHAR:
            if (wParam >= 32 && wParam < 127) {
                char buf[2] = { (char)wParam, '\0' };
                zl_ui_on_text_input(&g_app.ui, buf);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_KEYDOWN: {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            int kc = 0;
            if (wParam == VK_BACK) kc = 8;
            else if (wParam == VK_RETURN) kc = 13;
            else if (wParam == VK_ESCAPE) kc = 27;
            else if (wParam >= 'A' && wParam <= 'Z') kc = (int)wParam;
            if (kc) {
                zl_ui_on_key(&g_app.ui, kc, ctrl);
                process_pending_ui_action(hwnd);
                sync_modal_window_win32(g_app.hwnd);
                if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            render_clay_to_dib(w, h, g_app.modal_mouse_down, true);
            if (g_app.mem_dc) BitBlt(hdc, 0, 0, w, h, g_app.mem_dc, 0, 0, SRCCOPY);
            EndPaint(hwnd, &ps);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void sync_modal_window_win32(HWND main_hwnd) {
    int kind = 0, sw = 520, sh = 280;
    char ttl[160] = { 0 };
    bool want = zl_ui_get_modal_spec(&g_app.ui, &kind, ttl, sizeof(ttl), &sw, &sh);
    if (!want) {
        if (g_app.modal_hwnd) {
            HWND mh = g_app.modal_hwnd;
            g_app.modal_hwnd = NULL;
            g_app.modal_kind = 0;
            g_app.modal_title[0] = '\0';
            EnableWindow(main_hwnd, TRUE);
            DestroyWindow(mh);
            SetForegroundWindow(main_hwnd);
            InvalidateRect(main_hwnd, NULL, FALSE);
        }
        return;
    }
    if (g_app.modal_hwnd && kind == g_app.modal_kind && strcmp(ttl, g_app.modal_title) == 0) {
        update_titlebar_theme(g_app.modal_hwnd, zl_ui_is_dark(&g_app.ui));
        return;
    }
    if (g_app.modal_hwnd) {
        HWND old_mh = g_app.modal_hwnd;
        g_app.modal_hwnd = NULL;
        DestroyWindow(old_mh);
    }
    if (g_app.modal_clay_ctx) {
        Clay_Context *prev_ctx = Clay_GetCurrentContext();
        Clay_SetCurrentContext(g_app.modal_clay_ctx);
        sh = zl_ui_measure_modal_height(&g_app.ui, sw, 680);
        if (prev_ctx) Clay_SetCurrentContext(prev_ctx);
    }
    RECT wr = { 0, 0, sw, sh };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&wr, style, FALSE);
    int fw = wr.right - wr.left;
    int fh = wr.bottom - wr.top;
    RECT pr;
    GetWindowRect(main_hwnd, &pr);
    int mx = pr.left + ((pr.right - pr.left) - fw) / 2;
    int my = pr.top + ((pr.bottom - pr.top) - fh) / 2;
    if (mx < 0) mx = 0;
    if (my < 0) my = 0;

    static bool s_reg = false;
    if (!s_reg) {
        WNDCLASSA mc;
        memset(&mc, 0, sizeof(mc));
        mc.lpfnWndProc = ModalWndProc;
        mc.hInstance = GetModuleHandleA(NULL);
        mc.hIcon = LoadIconA(mc.hInstance, MAKEINTRESOURCEA(101));
        mc.lpszClassName = "ZuLauncherModalWnd";
        mc.hCursor = LoadCursorA(NULL, IDC_ARROW);
        RegisterClassA(&mc);
        s_reg = true;
    }
    g_app.modal_kind = kind;
    snprintf(g_app.modal_title, sizeof(g_app.modal_title), "%s", ttl);
    g_app.modal_mouse_x = -1.0f;
    g_app.modal_mouse_y = -1.0f;
    g_app.modal_mouse_down = false;
    EnableWindow(main_hwnd, FALSE);
    g_app.modal_hwnd = CreateWindowExA(WS_EX_DLGMODALFRAME, "ZuLauncherModalWnd", ttl,
                                       style, mx, my, fw, fh, main_hwnd, NULL,
                                       GetModuleHandleA(NULL), NULL);
    if (g_app.modal_hwnd) {
        ShowWindow(g_app.modal_hwnd, SW_SHOW);
        UpdateWindow(g_app.modal_hwnd);
    } else {
        EnableWindow(main_hwnd, TRUE);
    }
}

static void process_pending_ui_action(HWND hwnd) {
    if (g_app.ui.pending_beep) {
        bool warn = g_app.ui.pending_beep_warn;
        g_app.ui.pending_beep = false;
        MessageBeep(warn ? MB_ICONEXCLAMATION : MB_OK);
    }
    ZlPlatformAction act = g_app.ui.pending_action;
    g_app.ui.pending_action = ZL_ACTION_NONE;
    if (act == ZL_ACTION_NONE) return;

    char picked[ZL_PATH_MAX] = { 0 };
    switch (act) {
        case ZL_ACTION_PICK_ZUMA_DIR:
            if (pick_folder_dialog(hwnd, "Select Zuma Deluxe Game Folder", g_app.ui.game_root, picked, sizeof(picked))) {
                zl_ui_set_game_dir(&g_app.ui, picked);
            }
            break;
        case ZL_ACTION_PICK_MOD_ARCHIVE:
            if (pick_file_dialog(hwnd,
                                 "Mod/Patch Archives (*.zip;*.rar;*.7z;*.tar;*.tar.gz;*.tgz;*.tar.xz;*.tar.bz2)\0*.zip;*.rar;*.7z;*.tar;*.tgz;*.txz;*.tbz2;*.gz;*.xz;*.bz2;*.zst\0All Files (*.*)\0*.*\0",
                                 "Select Mod or Patch Archive", picked, sizeof(picked))) {
                zl_ui_begin_mod_source(&g_app.ui, picked);
            }
            break;
        case ZL_ACTION_PICK_MOD_DIR:
            if (pick_folder_dialog(hwnd, "Select Mod or Patch Folder", g_app.ui.game_root, picked, sizeof(picked))) {
                zl_ui_begin_mod_source(&g_app.ui, picked);
            }
            break;
        case ZL_ACTION_PICK_ZC_LOCAL_FILE:
            if (pick_file_dialog(hwnd, "ZuCompleluxe Packages (*.apk;*.zip;*.exe;*.tar.gz;*.tgz)\0*.apk;*.zip;*.exe;*.tar.gz;*.tgz;*.gz\0All Files (*.*)\0*.*\0", "Select ZuCompleluxe Package", picked, sizeof(picked))) {
                g_app.ui.zc_opts.from_local_file = true;
                snprintf(g_app.ui.zc_opts.local_pkg_path, sizeof(g_app.ui.zc_opts.local_pkg_path), "%s", picked);
            }
            break;
        case ZL_ACTION_PICK_LUXOR_DIR:
            if (pick_folder_dialog(hwnd, "Select Luxor Folder (containing data/data.mjz)", g_app.ui.game_root, picked, sizeof(picked))) {
                snprintf(g_app.ui.zlx_opts.luxor_path, sizeof(g_app.ui.zlx_opts.luxor_path), "%s", picked);
            }
            break;
        case ZL_ACTION_PICK_LUXOR_MJZ:
            if (pick_file_dialog(hwnd, "Luxor Archive (data.mjz)\0*.mjz\0All Files (*.*)\0*.*\0", "Select Luxor data.mjz File", picked, sizeof(picked))) {
                snprintf(g_app.ui.zlx_opts.luxor_path, sizeof(g_app.ui.zlx_opts.luxor_path), "%s", picked);
            }
            break;
        case ZL_ACTION_PICK_ZULUXER_LOCAL_FILE:
            if (pick_file_dialog(hwnd, "ZuLuxer Packages (*.zip;*.exe;*.apk)\0*.zip;*.exe;*.apk\0All Files (*.*)\0*.*\0", "Select ZuLuxer Package", picked, sizeof(picked))) {
                g_app.ui.zlx_opts.from_local_file = true;
                snprintf(g_app.ui.zlx_opts.local_pkg_path, sizeof(g_app.ui.zlx_opts.local_pkg_path), "%s", picked);
            }
            break;
        case ZL_ACTION_RUN_ZULUXER_INSTALL:
            g_app.ui.zlx_opts.is_zuluxer = true;
            start_worker(WORK_INSTALL_ZULUXER, "Installing ZuLuxer...");
            break;
        case ZL_ACTION_SETUP_SEPARATE:
            start_worker(WORK_SETUP_SEPARATE, "Separating into extras/...");
            break;
        case ZL_ACTION_RUN_ZC_INSTALL:
            start_worker(WORK_INSTALL_ZC, "Installing ZuCompleluxe...");
            break;
        case ZL_ACTION_LAUNCH_GAME:
            if (g_app.ui.cfg.minimize_on_launch && g_app.hwnd) {
                ShowWindow(g_app.hwnd, SW_MINIMIZE);
            }
            start_worker(WORK_LAUNCH_GAME, "Running Zuma Deluxe...");
            break;
        case ZL_ACTION_QUIT_GAME:
            if (g_game_proc) {
                TerminateProcess(g_game_proc, 0);
                zl_ui_push_log(&g_app.ui, "[LAUNCH] Stopping Zuma Deluxe...");
            }
            break;
        case ZL_ACTION_COMPRESS_MOD_MO3:
            start_worker(WORK_COMPRESS_MO3, "Compressing music (.mo3)...");
            break;
        case ZL_ACTION_TOGGLE_THEME:
            if (g_app.ui.cfg.theme == ZL_THEME_SYSTEM) {
                zl_ui_set_system_dark(&g_app.ui, is_system_dark_mode());
            }
            if (g_app.hwnd) {
                update_titlebar_theme(g_app.hwnd, zl_ui_is_dark(&g_app.ui));
                InvalidateRect(g_app.hwnd, NULL, FALSE);
            }
            if (g_app.modal_hwnd) {
                update_titlebar_theme(g_app.modal_hwnd, zl_ui_is_dark(&g_app.ui));
                InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            }
            break;
        case ZL_ACTION_VERIFY_REPO_AUTH:
            start_async_task(ASYNC_VERIFY_AUTH, g_app.ui.pending_prov);
            break;
        case ZL_ACTION_DISCONNECT_REPO:
            zl_repo_auth_disconnect(&g_app.ui.auth, g_app.ui.pending_prov);
            g_app.ui.repo_token_input[0] = '\0';
            snprintf(g_app.ui.repo_status[g_app.ui.pending_prov], 160, "Not Connected");
            snprintf(g_app.ui.repo_detail[g_app.ui.pending_prov], 256, "Disconnected. Enter a Personal Access Token to reconnect.");
            break;
        case ZL_ACTION_PASTE_TOKEN:
            if (OpenClipboard(hwnd)) {
                HANDLE hData = GetClipboardData(CF_TEXT);
                if (hData) {
                    const char *clip = (const char *)GlobalLock(hData);
                    if (clip) {
                        zl_ui_paste_token(&g_app.ui, clip);
                        GlobalUnlock(hData);
                    }
                }
                CloseClipboard();
            }
            break;
        case ZL_ACTION_CHECK_UPDATES:
            start_async_task(ASYNC_CHECK_UPDATES, 0);
            break;
        case ZL_ACTION_APPLY_LAUNCHER_UPDATE:
            start_worker(WORK_UPD_LAUNCHER, "Updating ZuLauncher...");
            break;
        case ZL_ACTION_APPLY_ZC_UPDATE:
            start_worker(WORK_UPD_ZC, "Updating ZuCompleluxe...");
            break;
        case ZL_ACTION_APPLY_ALL_UPDATES:
            start_worker(WORK_UPD_ALL, "Updating ZuCompleluxe & ZuLauncher...");
            break;
        case ZL_ACTION_CHECK_ZUPATHER:
            start_async_task(ASYNC_CHECK_ZUPATHER, 0);
            break;
        case ZL_ACTION_DOWNLOAD_ZUPATHER:
            start_worker(WORK_DL_ZUPATHER, "Downloading ZuPather...");
            break;
        case ZL_ACTION_REFRESH_CATALOG:
            start_async_task(ASYNC_REFRESH_CATALOG, 0);
            break;
        case ZL_ACTION_INSTALL_FEATURED:
            if (g_app.ui.selected_featured_idx >= 0 &&
                g_app.ui.selected_featured_idx < g_app.ui.featured.count) {
                g_app.pending_feat_entry = g_app.ui.featured.items[g_app.ui.selected_featured_idx];
                start_worker(WORK_INSTALL_FEATURED, "Installing partnered package...");
            }
            break;
        case ZL_ACTION_LAUNCH_ZUPATHER:
            if (g_app.ui.zupather.installed_bin_path[0]) {
                char zp_dir[ZL_PATH_MAX];
                zl_path_dirname(g_app.ui.zupather.installed_bin_path, zp_dir, sizeof(zp_dir));
                char cmd_line[ZL_PATH_MAX + 8];
                snprintf(cmd_line, sizeof(cmd_line), "\"%s\"", g_app.ui.zupather.installed_bin_path);
                STARTUPINFOA si;
                PROCESS_INFORMATION pi;
                memset(&si, 0, sizeof(si));
                si.cb = sizeof(si);
                si.dwFlags = STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_SHOWNORMAL;
                memset(&pi, 0, sizeof(pi));
                if (g_app.ui.game_root[0]) {
                    SetEnvironmentVariableA("ZULAUNCHER_ROOT", g_app.ui.game_root);
                }
                SetEnvironmentVariableA("ZULAUNCHER_MOD", g_app.ui.cfg.selected_mod);
                SetEnvironmentVariableA("ZULAUNCHER_PATCH", g_app.ui.cfg.selected_patch);
                if (CreateProcessA(g_app.ui.zupather.installed_bin_path, cmd_line, NULL, NULL, FALSE, 0, NULL, zp_dir, &si, &pi)) {
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                }
            }
            break;
        case ZL_ACTION_COPY_LOG: {
            char *buf = (char *)malloc(65536);
            if (buf) {
                zl_ui_format_all_logs(&g_app.ui, buf, 65536);
                size_t len = strlen(buf) + 1;
                if (OpenClipboard(hwnd)) {
                    EmptyClipboard();
                    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len);
                    if (hMem) {
                        char *dst = (char *)GlobalLock(hMem);
                        if (dst) { memcpy(dst, buf, len); GlobalUnlock(hMem); }
                        SetClipboardData(CF_TEXT, hMem);
                    }
                    CloseClipboard();
                }
                free(buf);
            }
            break;
        }
        case ZL_ACTION_OPEN_URL:
            if (g_app.ui.pending_url[0]) {
                ShellExecuteA(hwnd, "open", g_app.ui.pending_url, NULL, NULL, SW_SHOWNORMAL);
            }
            break;
        case ZL_ACTION_EXIT:
            PostMessageA(hwnd, WM_CLOSE, 0, 0);
            break;
        default:
            break;
    }
    g_app.dirty = true;
    sync_modal_window_win32(g_app.hwnd ? g_app.hwnd : hwnd);
    InvalidateRect(g_app.hwnd ? g_app.hwnd : hwnd, NULL, FALSE);
    if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_GETMINMAXINFO: {
            MINMAXINFO *mm = (MINMAXINFO *)lParam;
            mm->ptMinTrackSize.x = 640;
            mm->ptMinTrackSize.y = 628;
            return 0;
        }
        case WM_CREATE: {
            g_app.hwnd = hwnd;
            DragAcceptFiles(hwnd, TRUE);
            HICON hIcon = LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(101));
            if (hIcon) {
                SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
                SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
            }
            update_titlebar_theme(hwnd, zl_ui_is_dark(&g_app.ui));
            return 0;
        }
        case WM_DROPFILES: {
            HDROP hDrop = (HDROP)wParam;
            char drop_path[ZL_PATH_MAX] = { 0 };
            if (DragQueryFileA(hDrop, 0, drop_path, (UINT)sizeof(drop_path)) > 0 && !g_app.ui.busy) {
                if (zl_dir_exists(drop_path)) {
                    ZlValidationReport vr;
                    zl_validate_zuma_dir(drop_path, &vr);
                    if (vr.state != ZL_STATE_INVALID) {
                        zl_ui_set_game_dir(&g_app.ui, drop_path);
                    } else {
                        zl_ui_begin_mod_source(&g_app.ui, drop_path);
                    }
                } else {
                    zl_ui_begin_mod_source(&g_app.ui, drop_path);
                }
                g_app.dirty = true;
                sync_modal_window_win32(hwnd);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            DragFinish(hDrop);
            return 0;
        }
        case WM_SIZE:
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_MOUSEMOVE: {
            float nx = (float)GET_X_LPARAM(lParam);
            float ny = (float)GET_Y_LPARAM(lParam);
            if (nx != g_app.mouse_x || ny != g_app.mouse_y) {
                g_app.mouse_x = nx;
                g_app.mouse_y = ny;
                if (g_app.mouse_down) {
                    if (g_app.main_clay_ctx) Clay_SetCurrentContext(g_app.main_clay_ctx);
                    zl_ui_handle_pointer_move(&g_app.ui, nx, ny);
                }
                g_app.dirty = true;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            g_app.mouse_x = (float)GET_X_LPARAM(lParam);
            g_app.mouse_y = (float)GET_Y_LPARAM(lParam);
            g_app.mouse_down = true;
            {
                if (g_app.main_clay_ctx) Clay_SetCurrentContext(g_app.main_clay_ctx);
                if (zl_ui_handle_pointer_down(&g_app.ui, g_app.mouse_x, g_app.mouse_y)) {
                    SetCapture(hwnd);
                } else {
                    RECT rc;
                    GetClientRect(hwnd, &rc);
                    dispatch_win32_click(hwnd, rc.right - rc.left, rc.bottom - rc.top,
                                         g_app.mouse_x, g_app.mouse_y, false);
                }
            }
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONUP:
            g_app.mouse_down = false;
            if (g_app.ui.scroll_drag_kind != 0) {
                zl_ui_handle_pointer_up(&g_app.ui);
                if (GetCapture() == hwnd) ReleaseCapture();
            }
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_RBUTTONUP:
            g_app.mouse_x = (float)GET_X_LPARAM(lParam);
            g_app.mouse_y = (float)GET_Y_LPARAM(lParam);
            if (g_app.main_clay_ctx) Clay_SetCurrentContext(g_app.main_clay_ctx);
            zl_ui_handle_right_click(&g_app.ui, g_app.mouse_x, g_app.mouse_y);
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_CAPTURECHANGED:
            if (g_app.ui.scroll_drag_kind != 0) {
                zl_ui_handle_pointer_up(&g_app.ui);
                g_app.mouse_down = false;
                g_app.dirty = true;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_MOUSEWHEEL: {
            RECT rc;
            GetClientRect(hwnd, &rc);
            float dy = (float)GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f;
            bool shift = (LOWORD(wParam) & MK_SHIFT) != 0 || (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (g_app.main_clay_ctx) Clay_SetCurrentContext(g_app.main_clay_ctx);
            zl_ui_handle_scroll_ex(&g_app.ui, (float)(rc.right - rc.left), (float)(rc.bottom - rc.top), g_app.mouse_x, 0.0f, dy, shift);
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case 0x020E: { /* WM_MOUSEHWHEEL */
            RECT rc;
            GetClientRect(hwnd, &rc);
            float dx = (float)GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f;
            if (g_app.main_clay_ctx) Clay_SetCurrentContext(g_app.main_clay_ctx);
            zl_ui_handle_scroll_ex(&g_app.ui, (float)(rc.right - rc.left), (float)(rc.bottom - rc.top), g_app.mouse_x, dx, 0.0f, false);
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_CHAR: {
            if (wParam >= 32 && wParam < 127) {
                char buf[2] = { (char)wParam, '\0' };
                zl_ui_on_text_input(&g_app.ui, buf);
                g_app.dirty = true;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_KEYDOWN: {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            int kc = 0;
            if (wParam == VK_BACK) kc = 8;
            else if (wParam == VK_RETURN) kc = 13;
            else if (wParam == VK_ESCAPE) kc = 27;
            else if (wParam == VK_LEFT) kc = ZL_KEY_LEFT;
            else if (wParam == VK_RIGHT) kc = ZL_KEY_RIGHT;
            else if (wParam == VK_HOME) kc = ZL_KEY_HOME;
            else if (wParam == VK_F5) kc = 116;
            else if (wParam == VK_OEM_COMMA) kc = ',';
            else if (wParam >= 'A' && wParam <= 'Z') kc = (int)wParam;
            if (kc) {
                zl_ui_on_key(&g_app.ui, kc, ctrl);
                process_pending_ui_action(hwnd);
                g_app.dirty = true;
                sync_modal_window_win32(hwnd);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_ZL_LOG_MSG: {
            char *s = (char *)lParam;
            if (s) {
                zl_ui_push_log(&g_app.ui, s);
                free(s);
                g_app.dirty = true;
                InvalidateRect(hwnd, NULL, FALSE);
                if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_ZL_ASYNC_DONE: {
            ZlWinAsyncResult *res = (ZlWinAsyncResult *)lParam;
            if (res) {
                if (res->kind == ASYNC_VERIFY_AUTH) {
                    int p = (res->prov == ZL_PROV_GITLAB) ? 1 : 0;
                    g_app.ui.repo_busy[p] = false;
                    if (res->ok) {
                        g_app.ui.auth = res->auth_copy;
                        g_app.ui.repo_token_input[0] = '\0';
                        zl_ui_push_log(&g_app.ui, p == 1 ? "[AUTH] GitLab session verified." : "[AUTH] GitHub session verified.");
                    }
                    if (res->status[0]) snprintf(g_app.ui.repo_status[p], 160, "%s", res->status);
                    if (res->detail[0]) snprintf(g_app.ui.repo_detail[p], 256, "%s", res->detail);
                } else if (res->kind == ASYNC_CHECK_UPDATES) {
                    g_app.ui.updates = res->upd_copy;
                    g_app.ui.updates.checking = false;
                    g_app.ui.zupather = res->upd_copy.zupather;
                    g_app.ui.zupather.checking = false;
                    if (g_app.ui.updates.launcher.update_available) {
                        char umsg[256];
                        snprintf(umsg, sizeof(umsg), "[UPDATE] ZuLauncher %s is available! Open Help -> Check for Updates...",
                                 g_app.ui.updates.launcher.tag);
                        zl_ui_push_log(&g_app.ui, umsg);
                    } else if ((g_app.ui.updates.installed_zc_valid && g_app.ui.updates.compleluxe.update_available) ||
                               (g_app.ui.updates.zupather.installed_locally && g_app.ui.updates.zupather.release.update_available)) {
                        zl_ui_push_log(&g_app.ui, "[UPDATE] Ecosystem package/tool update available! Open Help -> Check for Updates...");
                    }
                } else if (res->kind == ASYNC_CHECK_ZUPATHER) {
                    g_app.ui.zupather = res->zp_copy;
                    g_app.ui.zupather.checking = false;
                } else if (res->kind == ASYNC_REFRESH_CATALOG) {
                    res->feat_copy.checking = false;
                    g_app.ui.featured = res->feat_copy;
                    zl_featured_refresh_installed(g_app.ui.game_root, &g_app.ui.catalog, &g_app.ui.featured);
                }
                free(res);
                g_app.dirty = true;
                InvalidateRect(hwnd, NULL, FALSE);
                if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_SETTINGCHANGE:
            zl_ui_set_system_dark(&g_app.ui, is_system_dark_mode());
            update_titlebar_theme(hwnd, zl_ui_is_dark(&g_app.ui));
            if (g_app.modal_hwnd) {
                update_titlebar_theme(g_app.modal_hwnd, zl_ui_is_dark(&g_app.ui));
                InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            }
            g_app.dirty = true;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_ZL_WORKER_DONE: {
            if (g_app.worker_thread) {
                CloseHandle(g_app.worker_thread);
                g_app.worker_thread = NULL;
            }
            g_app.ui.busy = false;
            zl_ui_refresh(&g_app.ui);
            ZlWorkKind kind = (ZlWorkKind)wParam;
            bool ok = (lParam != 0);
            if (kind == WORK_SETUP_SEPARATE) {
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] Separated into extras/ cleanly!" : "[FAIL] Separation encountered errors.");
            } else if (kind == WORK_INSTALL_ZC) {
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] ZuCompleluxe installed into extras/!" : "[FAIL] ZuCompleluxe install failed.");
            } else if (kind == WORK_INSTALL_ZULUXER) {
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] ZuLuxer installed into extras/!" : "[FAIL] ZuLuxer install failed.");
            } else if (kind == WORK_LAUNCH_GAME) {
                zl_ui_push_log(&g_app.ui, "[READY] Session ended.");
            } else if (kind == WORK_UPD_LAUNCHER || kind == WORK_UPD_ALL) {
                if (g_app.should_exit_after_worker) {
                    PostMessageA(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                }
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] Updates applied." : "[FAIL] Update failed.");
            } else if (kind == WORK_UPD_ZC) {
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] ZuCompleluxe updated!" : "[FAIL] ZuCompleluxe update failed.");
            } else if (kind == WORK_DL_ZUPATHER) {
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] ZuPather ready in extras/tools/ZuPather/." : "[FAIL] ZuPather download failed.");
            } else if (kind == WORK_INSTALL_FEATURED) {
                zl_ui_push_log(&g_app.ui, ok ? "[DONE] Partnered package installed into extras/." : "[FAIL] Partnered package install failed.");
            }
            if (!zl_ui_safeguard_is_muted(&g_app.ui, ZL_SAFE_SOUND_ALERTS)) {
                MessageBeep(ok ? MB_OK : MB_ICONEXCLAMATION);
            }
            g_app.dirty = true;
            sync_modal_window_win32(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            if (g_app.modal_hwnd) InvalidateRect(g_app.modal_hwnd, NULL, FALSE);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            render_clay_to_dib(w, h, g_app.mouse_down, false);
            if (g_app.mem_dc) {
                BitBlt(hdc, 0, 0, w, h, g_app.mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static bool save_dib_to_bmp(const char *path, int w, int h, const void *bits) {
    if (!path || !bits || w <= 0 || h <= 0) return false;
    uint32_t img_sz = (uint32_t)w * (uint32_t)h * 4u;
    BITMAPFILEHEADER bfh;
    memset(&bfh, 0, sizeof(bfh));
    bfh.bfType = 0x4D42;
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    bfh.bfSize = bfh.bfOffBits + img_sz;

    BITMAPINFOHEADER bih;
    memset(&bih, 0, sizeof(bih));
    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = w;
    bih.biHeight = -h;
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = img_sz;

    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    fwrite(&bfh, 1, sizeof(bfh), fp);
    fwrite(&bih, 1, sizeof(bih), fp);
    fwrite(bits, 1, img_sz, fp);
    fclose(fp);
    return true;
}

static bool next_cli_token(const char **pcur, char *out, size_t cap) {
    const char *p = *pcur;
    while (*p == ' ' || *p == '\t') ++p;
    if (!*p) {
        *pcur = p;
        return false;
    }
    size_t n = 0;
    bool in_quote = false;
    while (*p) {
        if (*p == '"') {
            in_quote = !in_quote;
            ++p;
            continue;
        }
        if (!in_quote && (*p == ' ' || *p == '\t')) break;
        if (n + 1 < cap) out[n++] = *p;
        ++p;
    }
    out[n] = '\0';
    *pcur = p;
    return true;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    (void)lpCmdLine;

    InitCommonControls();

    /* Default initial dir: directory containing ZuLauncher.exe (unless --dir provided) */
    char self_path[MAX_PATH] = { 0 };
    GetModuleFileNameA(NULL, self_path, sizeof(self_path));
    snprintf(g_app.self_path, sizeof(g_app.self_path), "%s", self_path);
    zl_updater_cleanup_self_residuals(self_path);
    char self_dir[MAX_PATH] = { 0 };
    zl_path_dirname(self_path, self_dir, sizeof(self_dir));

    char cli_dir[ZL_PATH_MAX] = { 0 };
    char cli_validate[ZL_PATH_MAX] = { 0 };
    char cli_shot[ZL_PATH_MAX] = { 0 };
    const char *cmd_cur = GetCommandLineA();
    char tok[ZL_PATH_MAX] = { 0 };
    /* Skip executable token */
    next_cli_token(&cmd_cur, tok, sizeof(tok));
    while (next_cli_token(&cmd_cur, tok, sizeof(tok))) {
        if (zl_stricmp(tok, "--dir") == 0) {
            next_cli_token(&cmd_cur, cli_dir, sizeof(cli_dir));
        } else if (zl_stricmp(tok, "--validate") == 0) {
            next_cli_token(&cmd_cur, cli_validate, sizeof(cli_validate));
        } else if (zl_stricmp(tok, "--screenshot") == 0) {
            next_cli_token(&cmd_cur, cli_shot, sizeof(cli_shot));
        }
    }

    if (cli_validate[0]) {
        ZlValidationReport r;
        zl_validate_zuma_dir(cli_validate, &r);
        printf("state=%s edition=%s exe=%s missing=%d\n",
               zl_state_label(r.state), r.edition_name, r.exe_name, r.missing_count);
        return (r.state == ZL_STATE_INVALID) ? 1 : 0;
    }

    HDC scr = GetDC(NULL);
    g_app.measure_dc = CreateCompatibleDC(scr);
    ReleaseDC(NULL, scr);
    init_fonts();

    uint32_t mem_sz = Clay_MinMemorySize();
    g_app.clay_mem = (uint8_t *)calloc(1, mem_sz);
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(mem_sz, g_app.clay_mem);
    g_app.main_clay_ctx = Clay_Initialize(arena, (Clay_Dimensions){ 840.0f, 600.0f }, (Clay_ErrorHandler){ handle_clay_err, NULL });
    Clay_SetMeasureTextFunction(measure_clay_text, NULL);

    g_app.modal_clay_mem = (uint8_t *)calloc(1, mem_sz);
    Clay_Arena m_arena = Clay_CreateArenaWithCapacityAndMemory(mem_sz, g_app.modal_clay_mem);
    g_app.modal_clay_ctx = Clay_Initialize(m_arena, (Clay_Dimensions){ 560.0f, 400.0f }, (Clay_ErrorHandler){ handle_clay_err, NULL });
    Clay_SetMeasureTextFunction(measure_clay_text, NULL);
    Clay_SetCurrentContext(g_app.main_clay_ctx);

    zl_ui_init(&g_app.ui, cli_dir[0] ? cli_dir : self_dir);
    zl_ui_set_system_dark(&g_app.ui, is_system_dark_mode());

    if (cli_shot[0]) {
        render_clay_to_dib(780, 756, false, false);
        save_dib_to_bmp(cli_shot, 780, 756, g_app.mem_bits);
        return 0;
    }

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(101));
    wc.lpszClassName = "ZuLauncherWnd";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(
        0, "ZuLauncherWnd", "ZuLauncher " ZL_VERSION_STR,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 780, 756,
        NULL, NULL, hInst, NULL
    );
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    if (g_app.ui.cfg.auto_update_mode > 0) {
        g_app.ui.updates.checking = true;
        start_async_task(ASYNC_CHECK_UPDATES, 0);
    }

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
