#include <algorithm>
#include <cmath>
#include <map>

#include <Windows.h>
#include <d3d9.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#include "glyphText.h"
#include "utf8_to_utf16.h"

struct glyphText::Face {
    std::vector<uint8_t> data;
    stbtt_fontinfo info;
};

// Pixels around the text so that antialiased edges and the emboldening are not clipped
static const int pad = 2;

static std::map<std::wstring, std::unique_ptr<glyphText::Face>> faces{};

static std::wstring lowerKey(const std::string& family) {
    std::wstring key = utf8_to_utf16(family);
    CharLowerBuffW(&key[0], static_cast<DWORD>(key.size()));
    return key;
}

static std::unique_ptr<glyphText::Face> makeFace(std::vector<uint8_t>&& ttf, int index) {
    if (ttf.empty()) {
        return nullptr;
    }
    auto f = std::make_unique<glyphText::Face>();
    f->data = std::move(ttf);
    int offset = stbtt_GetFontOffsetForIndex(f->data.data(), index);
    if (offset < 0 || 0 == stbtt_InitFont(&f->info, f->data.data(), offset)) {
        return nullptr;
    }
    return f;
}

static std::vector<uint8_t> readFile(const std::wstring& path) {
    std::vector<uint8_t> data{};
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return data;
    }
    DWORD size = GetFileSize(h, NULL);
    DWORD got = 0;
    if (size != INVALID_FILE_SIZE) {
        data.resize(size);
        if (0 == ReadFile(h, data.data(), size, &got, NULL) || got != size) {
            data.clear();
        }
    }
    CloseHandle(h);
    return data;
}

// Windows lists installed fonts as "Arial (TrueType)" or "Microsoft YaHei & Microsoft YaHei UI (TrueType)" = file name.
// The families of a .ttc are listed in the order of the faces inside it.
static bool installedFont(const std::string& family, std::wstring& path, int& index) {
    const std::wstring want = utf8_to_utf16(family);
    for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER }) {
        HKEY key = NULL;
        if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 0, KEY_READ, &key) != ERROR_SUCCESS) {
            continue;
        }
        wchar_t name[256];
        wchar_t file[MAX_PATH];
        for (DWORD i = 0;; ++i) {
            DWORD nameLen = 256;
            DWORD fileBytes = sizeof(file);
            DWORD type = 0;
            LONG r = RegEnumValueW(key, i, name, &nameLen, NULL, &type, reinterpret_cast<BYTE*>(file), &fileBytes);
            if (r == ERROR_NO_MORE_ITEMS) {
                break;
            }
            if (r != ERROR_SUCCESS || type != REG_SZ) {
                continue;
            }

            std::wstring families{ name, nameLen };
            size_t suffix = families.rfind(L" (");
            if (suffix != std::wstring::npos) {
                families.resize(suffix);
            }

            size_t start = 0;
            int idx = 0;
            for (;;) {
                size_t end = families.find(L" & ", start);
                std::wstring one = families.substr(start, end == std::wstring::npos ? end : end - start);
                if (0 == _wcsicmp(one.c_str(), want.c_str())) {
                    path = file;
                    if (path.find(L'\\') == std::wstring::npos) {
                        wchar_t windir[MAX_PATH];
                        GetWindowsDirectoryW(windir, MAX_PATH);
                        path = std::wstring(windir) + L"\\Fonts\\" + path;
                    }
                    index = idx;
                    RegCloseKey(key);
                    return true;
                }
                if (end == std::wstring::npos) {
                    break;
                }
                start = end + 3;
                ++idx;
            }
        }
        RegCloseKey(key);
    }
    return false;
}

const glyphText::Face* glyphText::face(const std::string& family) {
    std::wstring key = lowerKey(family);
    auto it = faces.find(key);
    if (it == faces.end()) {
        std::wstring path{};
        int index = 0;
        std::unique_ptr<Face> loaded{};
        if (installedFont(family, path, index)) {
            loaded = makeFace(readFile(path), index);
        }
        it = faces.emplace(key, std::move(loaded)).first;
    }
    return it->second.get();
}

void glyphText::addFace(const std::string& family, std::vector<uint8_t>&& ttf) {
    faces[lowerKey(family)] = makeFace(std::move(ttf), 0);
}

bool glyphText::covers(const Face* face, const std::wstring& text) {
    for (wchar_t ch : text) {
        if (ch >= 0x20 && 0 == stbtt_FindGlyphIndex(&face->info, ch)) {
            return false;
        }
    }
    return true;
}

// Walks the pen along the line, calls emit(glyph, penX) for each glyph, and returns the line width.
template <class Emit>
static int layout(const stbtt_fontinfo* info, float scale, const std::wstring& text, Emit emit) {
    float pen = 0.0f;
    int previous = 0;
    for (wchar_t ch : text) {
        if (ch < 0x20) {
            continue;
        }
        int glyph = stbtt_FindGlyphIndex(info, ch);
        if (previous != 0) {
            pen += scale * stbtt_GetGlyphKernAdvance(info, previous, glyph);
        }
        emit(glyph, pen);
        int advance = 0;
        int bearing = 0;
        stbtt_GetGlyphHMetrics(info, glyph, &advance, &bearing);
        pen += scale * advance;
        previous = glyph;
    }
    return static_cast<int>(std::ceil(pen));
}

void glyphText::measure(const Font& font, const std::string& utf8, int& width, int& height) {
    const stbtt_fontinfo* info = &font.face->info;
    width = layout(info, stbtt_ScaleForPixelHeight(info, font.px), utf8_to_utf16(utf8), [](int, float) {});
    height = static_cast<int>(std::ceil(font.px));
}

glyphText::Line::Line(IDirect3DTexture9* texture, int width, int height, int pad)
    : m_width(width), m_height(height), m_texture(texture), m_pad(pad) {
}

glyphText::Line::~Line() {
    m_texture->Release();
}

std::shared_ptr<glyphText::Line> glyphText::makeLine(LPDIRECT3DDEVICE9 device, const Font& font, const std::string& utf8) {
    const stbtt_fontinfo* info = &font.face->info;
    const float scale = stbtt_ScaleForPixelHeight(info, font.px);
    const std::wstring text = utf8_to_utf16(utf8);

    int ascent = 0;
    stbtt_GetFontVMetrics(info, &ascent, NULL, NULL);
    const int baseline = pad + static_cast<int>(std::floor(ascent * scale + 0.5f));

    int width = 0;
    int height = 0;
    measure(font, utf8, width, height);
    const int texW = width + 2 * pad;
    const int texH = height + 2 * pad;

    std::vector<uint8_t> coverage(static_cast<size_t>(texW) * texH, 0);
    std::vector<uint8_t> bitmap{};
    layout(info, scale, text, [&](int glyph, float pen) {
        const float whole = std::floor(pen);
        const float fraction = pen - whole;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetGlyphBitmapBoxSubpixel(info, glyph, scale, scale, fraction, 0.0f, &x0, &y0, &x1, &y1);
        const int bw = x1 - x0;
        const int bh = y1 - y0;
        if (bw <= 0 || bh <= 0) {
            return;
        }
        bitmap.assign(static_cast<size_t>(bw) * bh, 0);
        stbtt_MakeGlyphBitmapSubpixel(info, bitmap.data(), bw, bh, bw, scale, scale, fraction, 0.0f, glyph);

        const int left = pad + static_cast<int>(whole) + x0;
        const int top = baseline + y0;
        for (int y = 0; y < bh; ++y) {
            if (top + y < 0 || top + y >= texH) {
                continue;
            }
            for (int x = 0; x < bw; ++x) {
                if (left + x < 0 || left + x >= texW) {
                    continue;
                }
                uint8_t& c = coverage[static_cast<size_t>(top + y) * texW + left + x];
                c = static_cast<uint8_t>((std::min)(255, c + bitmap[static_cast<size_t>(y) * bw + x]));
            }
        }
    });

    // Synthetic bold, one pixel to the right. The combat text has always been drawn semi bold or bold
    for (int y = 0; y < texH; ++y) {
        uint8_t* row = &coverage[static_cast<size_t>(y) * texW];
        for (int x = texW - 1; x > 0; --x) {
            row[x] = (std::max)(row[x], row[x - 1]);
        }
    }

    IDirect3DTexture9* texture = NULL;
    if (FAILED(device->CreateTexture(texW, texH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, NULL))) {
        return nullptr;
    }
    D3DLOCKED_RECT locked = {};
    if (FAILED(texture->LockRect(0, &locked, NULL, 0))) {
        texture->Release();
        return nullptr;
    }
    for (int y = 0; y < texH; ++y) {
        uint32_t* row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(locked.pBits) + static_cast<size_t>(y) * locked.Pitch);
        for (int x = 0; x < texW; ++x) {
            row[x] = (static_cast<uint32_t>(coverage[static_cast<size_t>(y) * texW + x]) << 24) | 0x00ffffff;
        }
    }
    texture->UnlockRect(0);

    return std::make_shared<Line>(texture, width, height, pad);
}

// --- Drawing ---------------------------------------------------------------

struct StateValue {
    DWORD type;
    DWORD value;
};

static const StateValue renderStates[] = {
    { D3DRS_ZENABLE, FALSE },
    { D3DRS_ZWRITEENABLE, FALSE },
    { D3DRS_ALPHATESTENABLE, FALSE },
    { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA },
    { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA },
    { D3DRS_CULLMODE, D3DCULL_NONE },
    { D3DRS_ALPHABLENDENABLE, TRUE },
    { D3DRS_FOGENABLE, FALSE },
    { D3DRS_STENCILENABLE, FALSE },
    { D3DRS_CLIPPING, TRUE },
    { D3DRS_LIGHTING, FALSE },
    { D3DRS_COLORWRITEENABLE, 0xf },
    { D3DRS_SCISSORTESTENABLE, FALSE },
};

// Modulate the texture with the vertex color
static const StateValue stageStates[] = {
    { D3DTSS_COLOROP, D3DTOP_MODULATE },
    { D3DTSS_COLORARG1, D3DTA_TEXTURE },
    { D3DTSS_COLORARG2, D3DTA_DIFFUSE },
    { D3DTSS_ALPHAOP, D3DTOP_MODULATE },
    { D3DTSS_ALPHAARG1, D3DTA_TEXTURE },
    { D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
    { D3DTSS_TEXCOORDINDEX, 0 },
    { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
};

// The quads are drawn 1:1, so no filtering
static const StateValue samplerStates[] = {
    { D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP },
    { D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP },
    { D3DSAMP_MAGFILTER, D3DTEXF_POINT },
    { D3DSAMP_MINFILTER, D3DTEXF_POINT },
    { D3DSAMP_MIPFILTER, D3DTEXF_NONE },
};

static const DWORD quadFVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};

static LPDIRECT3DDEVICE9 drawDevice = NULL;
static DWORD savedRender[ARRAYSIZE(renderStates)];
static DWORD savedStage[ARRAYSIZE(stageStates)];
static DWORD savedSampler[ARRAYSIZE(samplerStates)];
static DWORD savedStage1ColorOp = 0;
static DWORD savedFVF = 0;
static IDirect3DBaseTexture9* savedTexture = NULL;
static IDirect3DVertexShader9* savedVertexShader = NULL;
static IDirect3DPixelShader9* savedPixelShader = NULL;
static IDirect3DVertexBuffer9* savedStream = NULL;
static UINT savedStreamOffset = 0;
static UINT savedStreamStride = 0;

void glyphText::begin(LPDIRECT3DDEVICE9 device) {
    drawDevice = device;

    for (int i = 0; i < ARRAYSIZE(renderStates); ++i) {
        device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(renderStates[i].type), &savedRender[i]);
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(renderStates[i].type), renderStates[i].value);
    }
    for (int i = 0; i < ARRAYSIZE(stageStates); ++i) {
        device->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(stageStates[i].type), &savedStage[i]);
        device->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(stageStates[i].type), stageStates[i].value);
    }
    for (int i = 0; i < ARRAYSIZE(samplerStates); ++i) {
        device->GetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(samplerStates[i].type), &savedSampler[i]);
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(samplerStates[i].type), samplerStates[i].value);
    }
    device->GetTextureStageState(1, D3DTSS_COLOROP, &savedStage1ColorOp);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);

    device->GetFVF(&savedFVF);
    device->GetTexture(0, &savedTexture);
    device->GetVertexShader(&savedVertexShader);
    device->GetPixelShader(&savedPixelShader);
    // DrawPrimitiveUP() unbinds stream 0
    device->GetStreamSource(0, &savedStream, &savedStreamOffset, &savedStreamStride);

    device->SetFVF(quadFVF);
    device->SetVertexShader(NULL);
    device->SetPixelShader(NULL);
}

void glyphText::draw(const Line& line, int x, int y, D3DCOLOR color) {
    // Direct3D 9 pixel centers are half a pixel off the vertex positions
    const float x0 = static_cast<float>(x - line.m_pad) - 0.5f;
    const float y0 = static_cast<float>(y - line.m_pad) - 0.5f;
    const float x1 = x0 + static_cast<float>(line.m_width + 2 * line.m_pad);
    const float y1 = y0 + static_cast<float>(line.m_height + 2 * line.m_pad);
    const Vertex quad[4] = {
        { x0, y0, 0.0f, 1.0f, color, 0.0f, 0.0f },
        { x1, y0, 0.0f, 1.0f, color, 1.0f, 0.0f },
        { x0, y1, 0.0f, 1.0f, color, 0.0f, 1.0f },
        { x1, y1, 0.0f, 1.0f, color, 1.0f, 1.0f },
    };
    drawDevice->SetTexture(0, line.m_texture);
    drawDevice->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
}

void glyphText::end() {
    LPDIRECT3DDEVICE9 device = drawDevice;

    for (int i = 0; i < ARRAYSIZE(renderStates); ++i) {
        device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(renderStates[i].type), savedRender[i]);
    }
    for (int i = 0; i < ARRAYSIZE(stageStates); ++i) {
        device->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(stageStates[i].type), savedStage[i]);
    }
    for (int i = 0; i < ARRAYSIZE(samplerStates); ++i) {
        device->SetSamplerState(0, static_cast<D3DSAMPLERSTATETYPE>(samplerStates[i].type), savedSampler[i]);
    }
    device->SetTextureStageState(1, D3DTSS_COLOROP, savedStage1ColorOp);
    device->SetFVF(savedFVF);

    // The getters hand out referenced interfaces
    device->SetTexture(0, savedTexture);
    if (savedTexture != NULL) {
        savedTexture->Release();
        savedTexture = NULL;
    }
    device->SetVertexShader(savedVertexShader);
    if (savedVertexShader != NULL) {
        savedVertexShader->Release();
        savedVertexShader = NULL;
    }
    device->SetPixelShader(savedPixelShader);
    if (savedPixelShader != NULL) {
        savedPixelShader->Release();
        savedPixelShader = NULL;
    }
    device->SetStreamSource(0, savedStream, savedStreamOffset, savedStreamStride);
    if (savedStream != NULL) {
        savedStream->Release();
        savedStream = NULL;
    }
}
