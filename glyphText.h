#pragma once

#include <memory>
#include <string>
#include <vector>

#include <Windows.h>
#include <d3d9.h>

// Single-line text for the floating combat text, with no d3dx9 and no GDI font objects.
// A line is rasterized once from a TTF into a managed-pool texture, which survives IDirect3DDevice9::Reset(),
// and is drawn as one alpha-blended quad through the device the game already created.
namespace glyphText {
    struct Face;

    struct Font {
        const Face* face;
        float px; // cell height in pixels
    };

    // Looks a family name up in the faces registered by addFace(), then in the fonts installed in Windows.
    // Returns NULL when there is no such font.
    const Face* face(const std::string& family);
    void addFace(const std::string& family, std::vector<uint8_t>&& ttf);

    // True when the face has a real glyph for every character
    bool covers(const Face* face, const std::wstring& text);

    class Line {
    public:
        Line(IDirect3DTexture9* texture, int width, int height, int pad);
        ~Line();
        Line(const Line&) = delete;
        Line& operator=(const Line&) = delete;

        // Text extent in pixels
        const int m_width;
        const int m_height;

    private:
        friend void draw(const Line& line, int x, int y, D3DCOLOR color);
        IDirect3DTexture9* m_texture;
        int m_pad;
    };

    // Text extent without creating a texture
    void measure(const Font& font, const std::string& utf8, int& width, int& height);

    // NULL when the texture could not be created
    std::shared_ptr<Line> makeLine(LPDIRECT3DDEVICE9 device, const Font& font, const std::string& utf8);

    // Brackets the draw() calls: sets the render states a textured quad needs and restores the game's afterwards
    void begin(LPDIRECT3DDEVICE9 device);
    // The top left corner of the text lands on x, y
    void draw(const Line& line, int x, int y, D3DCOLOR color);
    void end();
}
