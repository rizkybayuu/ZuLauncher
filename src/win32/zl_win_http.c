#include "zl_win_http.h"
#include "../core/zl_version.h"

#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <httprequestid.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const GUID ZL_CLSID_HTTP_REQ = {0x2087C2F4u, 0x2CEFu, 0x4953u, {0xA8u, 0xABu, 0x66u, 0x77u, 0x9Bu, 0x67u, 0x04u, 0x95u}};
static const GUID ZL_IID_IDISPATCH  = {0x00020400u, 0x0000u, 0x0000u, {0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u}};
static const GUID ZL_IID_ISTREAM    = {0x0000000Cu, 0x0000u, 0x0000u, {0xC0u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u}};

static BSTR zl_utf8_to_bstr(const char *s) {
    if (!s) return NULL;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (wlen <= 0) return NULL;
    WCHAR *wbuf = (WCHAR *)malloc((size_t)wlen * sizeof(WCHAR));
    if (!wbuf) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, wbuf, wlen);
    BSTR b = SysAllocString(wbuf);
    free(wbuf);
    return b;
}

static bool zl_bstr_to_utf8(BSTR b, char *out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!b) return false;
    int n = WideCharToMultiByte(CP_UTF8, 0, b, -1, out, (int)cap, NULL, NULL);
    return n > 0;
}

static HRESULT zl_disp_invoke(IDispatch *pDisp, DISPID dispid, WORD wFlags, VARIANTARG *rgvarg, UINT cArgs, VARIANT *pRes) {
    if (!pDisp) return E_POINTER;
    DISPPARAMS dp;
    memset(&dp, 0, sizeof(dp));
    dp.rgvarg = rgvarg;
    dp.cArgs = cArgs;
    DISPID putid = DISPID_PROPERTYPUT;
    if (wFlags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) {
        dp.cNamedArgs = 1;
        dp.rgdispidNamedArgs = &putid;
    }
    EXCEPINFO excep;
    memset(&excep, 0, sizeof(excep));
    UINT arg_err = 0;
    if (pRes) VariantInit(pRes);
    return pDisp->lpVtbl->Invoke(pDisp, dispid, &IID_NULL, LOCALE_USER_DEFAULT, wFlags, &dp, pRes, &excep, &arg_err);
}

static void zl_set_req_header_line(IDispatch *pDisp, const char *hdr_line) {
    if (!pDisp || !hdr_line || !hdr_line[0]) return;
    const char *colon = strchr(hdr_line, ':');
    if (!colon) return;
    char key[128];
    size_t klen = (size_t)(colon - hdr_line);
    if (klen == 0 || klen >= sizeof(key)) return;
    memcpy(key, hdr_line, klen);
    key[klen] = '\0';
    const char *val = colon + 1;
    while (*val == ' ' || *val == '\t') val++;

    VARIANT hargs[2];
    VariantInit(&hargs[0]);
    VariantInit(&hargs[1]);
    hargs[1].vt = VT_BSTR; hargs[1].bstrVal = zl_utf8_to_bstr(key);
    hargs[0].vt = VT_BSTR; hargs[0].bstrVal = zl_utf8_to_bstr(val);
    if (hargs[1].bstrVal && hargs[0].bstrVal) {
        zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_SETREQUESTHEADER, DISPATCH_METHOD, hargs, 2, NULL);
    }
    VariantClear(&hargs[1]);
    VariantClear(&hargs[0]);
}

static bool zl_com_http_exec_depth(
    const char *url,
    const char *auth_hdr,
    const char *accept_hdr,
    long *out_http_code,
    char **out_body,
    size_t *out_len,
    const char *dst_path,
    int depth
) {
    if (out_http_code) *out_http_code = 0;
    if (!url || !url[0] || depth > 4) return false;

    HRESULT hr_co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool did_coinit = SUCCEEDED(hr_co);
    if (FAILED(hr_co) && hr_co != RPC_E_CHANGED_MODE) {
        return false;
    }

    IDispatch *pDisp = NULL;
    if (FAILED(CoCreateInstance(&ZL_CLSID_HTTP_REQ, NULL, CLSCTX_INPROC_SERVER, &ZL_IID_IDISPATCH, (void **)&pDisp)) || !pDisp) {
        if (did_coinit) CoUninitialize();
        return false;
    }

    bool ok = false;
    VARIANT args[4];
    for (int i = 0; i < 4; ++i) VariantInit(&args[i]);
    args[3].vt = VT_I4; args[3].lVal = 15000L;
    args[2].vt = VT_I4; args[2].lVal = 20000L;
    args[1].vt = VT_I4; args[1].lVal = 20000L;
    args[0].vt = VT_I4; args[0].lVal = 120000L;
    zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_SETTIMEOUTS, DISPATCH_METHOD, args, 4, NULL);

    VARIANT ua;
    VariantInit(&ua);
    ua.vt = VT_BSTR;
    ua.bstrVal = zl_utf8_to_bstr(ZL_APP_NAME "/" ZL_VERSION_NUM);
    if (ua.bstrVal) {
        VARIANT oargs[2];
        VariantInit(&oargs[0]); VariantInit(&oargs[1]);
        oargs[1].vt = VT_I4; oargs[1].lVal = 0;
        oargs[0] = ua;
        zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_OPTION, DISPATCH_PROPERTYPUT, oargs, 2, NULL);
        VariantClear(&ua);
    }

    VARIANT protos;
    VariantInit(&protos);
    protos.vt = VT_I4;
    protos.lVal = 0x00000A80L;
    {
        VARIANT pargs[2];
        pargs[1].vt = VT_I4; pargs[1].lVal = 9;
        pargs[0] = protos;
        zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_OPTION, DISPATCH_PROPERTYPUT, pargs, 2, NULL);
    }

    /* Disable auto-redirects when sending Authorization to api.github.com so S3 doesn't reject Authorization */
    bool manual_gh_redir = (auth_hdr && auth_hdr[0] && strstr(url, "api.github.com") != NULL && dst_path != NULL);
    if (manual_gh_redir) {
        VARIANT rargs[2];
        VariantInit(&rargs[0]); VariantInit(&rargs[1]);
        rargs[1].vt = VT_I4; rargs[1].lVal = 6; /* WinHttpRequestOption_EnableRedirects */
        rargs[0].vt = VT_BOOL; rargs[0].boolVal = VARIANT_FALSE;
        zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_OPTION, DISPATCH_PROPERTYPUT, rargs, 2, NULL);
    }

    VARIANT oargs[3];
    for (int i = 0; i < 3; ++i) VariantInit(&oargs[i]);
    oargs[2].vt = VT_BSTR; oargs[2].bstrVal = zl_utf8_to_bstr("GET");
    oargs[1].vt = VT_BSTR; oargs[1].bstrVal = zl_utf8_to_bstr(url);
    oargs[0].vt = VT_BOOL; oargs[0].boolVal = VARIANT_FALSE;
    if (oargs[2].bstrVal && oargs[1].bstrVal &&
        SUCCEEDED(zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_OPEN, DISPATCH_METHOD, oargs, 3, NULL))) {
        if (accept_hdr && accept_hdr[0]) {
            if (strchr(accept_hdr, ':')) {
                zl_set_req_header_line(pDisp, accept_hdr);
            } else {
                char tmp_acc[256];
                snprintf(tmp_acc, sizeof(tmp_acc), "Accept: %s", accept_hdr);
                zl_set_req_header_line(pDisp, tmp_acc);
            }
        }
        if (auth_hdr && auth_hdr[0]) {
            zl_set_req_header_line(pDisp, auth_hdr);
        }

        if (SUCCEEDED(zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_SEND, DISPATCH_METHOD, NULL, 0, NULL))) {
            VARIANT st_var;
            VariantInit(&st_var);
            if (SUCCEEDED(zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_STATUS, DISPATCH_PROPERTYGET, NULL, 0, &st_var)) &&
                st_var.vt == VT_I4) {
                long status = st_var.lVal;
                if (out_http_code) *out_http_code = status;

                if (manual_gh_redir && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)) {
                    VARIANT hname, hres;
                    VariantInit(&hname); VariantInit(&hres);
                    hname.vt = VT_BSTR; hname.bstrVal = zl_utf8_to_bstr("Location");
                    char redir_url[2048] = { 0 };
                    if (hname.bstrVal &&
                        SUCCEEDED(zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_GETRESPONSEHEADER, DISPATCH_METHOD, &hname, 1, &hres)) &&
                        hres.vt == VT_BSTR) {
                        zl_bstr_to_utf8(hres.bstrVal, redir_url, sizeof(redir_url));
                    }
                    VariantClear(&hname);
                    VariantClear(&hres);
                    VariantClear(&st_var);
                    VariantClear(&oargs[2]);
                    VariantClear(&oargs[1]);
                    pDisp->lpVtbl->Release(pDisp);
                    if (did_coinit) CoUninitialize();
                    if (redir_url[0]) {
                        return zl_com_http_exec_depth(redir_url, NULL, accept_hdr, out_http_code, out_body, out_len, dst_path, depth + 1);
                    }
                    return false;
                }

                if (status >= 200 && status < 300) {
                    VARIANT sr_var;
                    VariantInit(&sr_var);
                    IStream *pStream = NULL;
                    if (SUCCEEDED(zl_disp_invoke(pDisp, DISPID_HTTPREQUEST_RESPONSESTREAM, DISPATCH_PROPERTYGET, NULL, 0, &sr_var)) &&
                        (sr_var.vt == VT_UNKNOWN || sr_var.vt == VT_DISPATCH) && sr_var.punkVal) {
                        sr_var.punkVal->lpVtbl->QueryInterface(sr_var.punkVal, &ZL_IID_ISTREAM, (void **)&pStream);
                    }
                    if (pStream) {
                        if (dst_path) {
                            FILE *fp = fopen(dst_path, "wb");
                            if (fp) {
                                uint8_t buf[16384];
                                ULONG got = 0;
                                size_t total = 0;
                                ok = true;
                                while (pStream->lpVtbl->Read(pStream, buf, sizeof(buf), &got) == S_OK && got > 0) {
                                    if (fwrite(buf, 1, got, fp) != got) { ok = false; break; }
                                    total += got;
                                }
                                fclose(fp);
                                if (total == 0) ok = false;
                            }
                        } else if (out_body && out_len) {
                            size_t cap = 32768, used = 0;
                            char *acc = (char *)malloc(cap);
                            if (acc) {
                                uint8_t buf[8192];
                                ULONG got = 0;
                                ok = true;
                                while (pStream->lpVtbl->Read(pStream, buf, sizeof(buf), &got) == S_OK && got > 0) {
                                    if (used + got + 1 > cap) {
                                        if (cap >= 16u * 1024u * 1024u) { ok = false; break; }
                                        cap *= 2u;
                                        char *na = (char *)realloc(acc, cap);
                                        if (!na) { ok = false; break; }
                                        acc = na;
                                    }
                                    memcpy(acc + used, buf, got);
                                    used += got;
                                }
                                if (ok && used > 0) {
                                    acc[used] = '\0';
                                    *out_body = acc;
                                    *out_len = used;
                                } else {
                                    free(acc);
                                    ok = false;
                                }
                            }
                        }
                        pStream->lpVtbl->Release(pStream);
                    }
                    VariantClear(&sr_var);
                } else {
                    ok = true; /* HTTP error code obtained cleanly (e.g. 401/403/404) */
                }
            }
            VariantClear(&st_var);
        }
    }
    VariantClear(&oargs[2]);
    VariantClear(&oargs[1]);
    pDisp->lpVtbl->Release(pDisp);
    if (did_coinit) CoUninitialize();
    return ok;
}

static bool win_req_mem(const char *url, const char *auth_hdr, const char *accept_hdr, long *out_http_code, char **out_body, size_t *out_len, void *ctx) {
    (void)ctx;
    return zl_com_http_exec_depth(url, auth_hdr, accept_hdr, out_http_code, out_body, out_len, NULL, 0);
}

static bool win_dl_file(const char *url, const char *auth_hdr, const char *accept_hdr, const char *dst_path, long *out_http_code, void *ctx) {
    (void)ctx;
    return zl_com_http_exec_depth(url, auth_hdr, accept_hdr, out_http_code, NULL, NULL, dst_path, 0);
}

static const ZlHttpTransport s_win_http = {
    .request_mem = win_req_mem,
    .download_file = win_dl_file,
    .ctx = NULL
};

const ZlHttpTransport *zl_win_http_transport(void) {
    return &s_win_http;
}

bool zl_win_http_get(const char *url, char **out_body, size_t *out_len, void *ctx) {
    (void)ctx;
    if (!url || !out_body || !out_len) return false;
    long code = 0;
    bool ok = zl_com_http_exec_depth(url, NULL, "Accept: application/vnd.github+json, application/json", &code, out_body, out_len, NULL, 0);
    return ok && code >= 200 && code < 300;
}

bool zl_win_http_download(const char *url, const char *dst_path, void *ctx) {
    (void)ctx;
    if (!url || !dst_path) return false;
    long code = 0;
    bool ok = zl_com_http_exec_depth(url, NULL, NULL, &code, NULL, NULL, dst_path, 0);
    return ok && code >= 200 && code < 300;
}
