#pragma once

#include <string>
#include <unordered_map>
#include <utility>

#include <Windows.h>
#include <memory>

#include "glyphText.h"
#include "performanceProfiling.h"

namespace worldText {
    extern const int animationFPS;
    extern double nameplateHeight;

    enum FLOATING_DIRECTION { up, down, arc };

    class Floating {
    public:
        Floating(std::string text, uint64_t stickToGUID, int r, int g, int b, int a, FLOATING_DIRECTION direction, const glyphText::Font& font, LPDIRECT3DDEVICE9 device);

        // Return 1 = draw; 0 = invisible; -1 = end
        int update();
        void draw();
        void fastForward(int ffDistance);

        RECT m_rect;
    private:
        uint64_t m_stickToGUID;
        uint64_t m_playerGUID;
        int m_r;
        int m_g;
        int m_b;
        int m_a;
        std::shared_ptr<glyphText::Line> m_line;
        LARGE_INTEGER m_startTime;
        int m_width;
        int m_height;
        LARGE_INTEGER m_timingPrecision;
        double m_totalTime;
        double m_fadeOutTime;
        int m_floatingDistance;
        int m_shadowWeight;
        int m_offsetY;
        int m_offsetX;
        double m_arcRadius;
        int m_arcTowardsRight;
        double m_nameplatesOffset;
        FLOATING_DIRECTION m_direction;

        // The default copy constructor won't increase this, but we don't need it anyway.
        static uint64_t m_instanceCount;

        // Additional alpha blending
        double m_alpha;
    };

    class Crit {
    public:
        Crit(std::string text, uint64_t stickToGUID, int r, int g, int b, int a, const glyphText::Font& fontNormal, const glyphText::Font& fontBig, LPDIRECT3DDEVICE9 device);

        // Return 1 = draw; 0 = invisible; -1 = end
        int update();

        void draw();
        void push(int toX, int toY);
        bool intersect(const RECT& rect) const;

        RECT m_rect;
    private:
        uint64_t m_stickToGUID;
        uint64_t m_playerGUID;
        int m_r;
        int m_g;
        int m_b;
        int m_a;

        // Additional alpha blending
        double m_alpha;
        std::shared_ptr<glyphText::Line> m_lineNormal;
        std::shared_ptr<glyphText::Line> m_lineBig;
        bool m_drawBig;
        LARGE_INTEGER m_startTime;
        LARGE_INTEGER m_timingPrecision;
        double m_totalTime;
        double m_fadeOutTime;
        double m_nameplatesOffset;
        int m_shadowWeight;
        int m_floatingDistance;
        int m_width;
        int m_height;
        int m_pushStartX;
        int m_pushStartY;
        int m_pushEndX;
        int m_pushEndY;
        LARGE_INTEGER m_pushStartTime;
    };

    // Hit text over a unit frame portrait. The game's own fade runs the show: the addon calls set() every frame the
    // hit text is visible, and the text is drawn once per set(). A frame that is hidden stops calling, so nothing is drawn.
    class Portrait {
    public:
        // False when the texture could not be created. Only re-rasterizes when the text or font changed.
        bool set(const std::string& text, int r, int g, int b, double alpha, const glyphText::Font& font, LPDIRECT3DDEVICE9 device, int x, int y);
        // Draws the state of the last set(), once. False when set() was not called since the last draw.
        bool draw();

    private:
        std::shared_ptr<glyphText::Line> m_line;
        std::string m_text;
        glyphText::Font m_font = {};
        int m_r = 0;
        int m_g = 0;
        int m_b = 0;
        int m_x = 0;
        int m_y = 0;
        double m_alpha = 0.0;
        bool m_fresh = false;
    };

    class CritsGroup {
    public:
        CritsGroup(uint64_t stickToGUID, const glyphText::Font& fontNormal, const glyphText::Font& fontBig, LPDIRECT3DDEVICE9 device);

        // Return 1 = draw; 0 = invisible; -1 = end
        int update();

        void draw();
        bool intersect(const RECT& rect) const;
        void add(std::string text, int r, int g, int b, int a);

    private:
        uint64_t m_stickToGUID;
        glyphText::Font m_fontNormal;
        glyphText::Font m_fontBig;
        LPDIRECT3DDEVICE9 m_device;
        std::unordered_map< std::string, std::pair<int, Crit> > m_crits; // pair = {update result, the Crit instance}
        int m_pushWidth;
        int m_pushHeight;
    };
}
