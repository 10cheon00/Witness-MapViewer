#include "PuzzleView.h"
#include "PuzzleLocations.h"
#include <wrl/client.h>

#include <algorithm>
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <shlwapi.h>
#include <windowsx.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shlwapi.lib")

namespace {
using namespace Gdiplus;

// North is +Y in game. The rightmost strip of the PNG is a separate underground diagram.
// Calibrated against the Keep, Glass Factory, desert ruins and mountaintop.
constexpr int mapWidth = 1620, mapHeight = 1440;
constexpr float pixelsPerUnit = 3.1f;
const PointF origin{850.f, 818.f};

// GDI+ can read the stream lazily, so keep it alive for the lifetime of the bitmap.
struct Picture {
    Microsoft::WRL::ComPtr<IStream> stream;
    std::unique_ptr<Bitmap> bitmap;

    void Clear() {
        bitmap.reset();
        stream.Reset();
    }

    void Load(int id, LPCWSTR type) {
        Clear();
        HRSRC resource = FindResource(nullptr, MAKEINTRESOURCE(id), type);
        if (!resource) return;
        auto bytes = static_cast<const BYTE*>(LockResource(LoadResource(nullptr, resource)));
        if (!bytes) return;
        stream.Attach(SHCreateMemStream(bytes, SizeofResource(nullptr, resource)));
        if (!stream) return;
        bitmap.reset(Bitmap::FromStream(stream.Get()));
        if (bitmap && bitmap->GetLastStatus() != Ok) Clear();
    }

    explicit operator bool() const { return bitmap != nullptr; }
};

std::wstring Coordinates(const Panel& panel) {
    std::wostringstream info;
    info << L"0x" << std::hex << std::uppercase << std::setfill(L'0') << std::setw(5) << panel.id;
    const auto& p = panel.position;
    info << std::fixed << std::setprecision(1) << L"     X " << p[0] << L"     Y " << p[1] << L"     Z " << p[2];
    return info.str();
}

// Resample only visible pixels. GDI+ scaling a large image on each mouse move
// is expensive even when the source rectangle is clipped to the viewport.
struct MapRaster {
    std::vector<uint32_t> source, frame;
    std::vector<uint32_t> rows[2];

    // Sample at pixel centers, with a fixed-point weight for the second pixel.
    struct Sample {
        int first;
        unsigned weight;
    };
    std::vector<Sample> columns;

    static Sample At(float coordinate, int length) {
        float position = std::clamp(coordinate, 0.f, float(length - 1));
        int first = std::min(int(position), length - 2);
        return {first, unsigned((position - first) * 256 + 0.5f)};
    }

    // Interpolate red and blue in parallel, then green. The map is opaque.
    static uint32_t Blend(uint32_t a, uint32_t b, unsigned weight) {
        constexpr uint32_t rb = 0x00ff00ff, green = 0x0000ff00;
        auto mix = [&](uint32_t mask) {
            return (((a & mask) * (256 - weight) + (b & mask) * weight) >> 8) & mask;
        };
        return 0xff000000 | mix(rb) | mix(green);
    }

    static constexpr uint32_t sea = 0xffdcebf0;
    void Load(Bitmap* island) {
        source.resize(mapWidth * mapHeight);
        Bitmap pixels(mapWidth, mapHeight, mapWidth * 4, PixelFormat32bppPARGB,
            reinterpret_cast<BYTE*>(source.data()));
        {
            Graphics g(&pixels);
            if (g.DrawImage(island, 0, 0, 0, 0, mapWidth, mapHeight, UnitPixel) != Ok) {
                source.clear();
                return;
            }
        }
        // Lighten the terrain once. Fade the ocean into the viewport margins.
        for (int y = 0; y < mapHeight; ++y) {
            for (int x = 0; x < mapWidth; ++x) {
                auto& pixel = source[y * mapWidth + x];
                int edge = std::min({x, y, mapWidth - 1 - x, mapHeight - 1 - y});
                int r = (pixel >> 16) & 255, b = pixel & 255;
                int ocean = std::clamp((b - r - 14) * 3, 0, 205);
                pixel = Blend(pixel, 0xfffafaf5, 88);
                int fade = std::max(0, 128 - edge);
                pixel = Blend(pixel, sea, ocean + ((256 - ocean) * fade * fade) / 16384);
            }
        }
    }

    void Render(int width, int height, PointF center, PointF anchor, float scale) {
        frame.resize(size_t(width) * height);
        int left = std::clamp(int(anchor.X - center.X * scale), 0, width);
        int top = std::clamp(int(anchor.Y - center.Y * scale), 0, height);
        int right = std::clamp(int(anchor.X + (mapWidth - center.X) * scale + 1), left, width);
        int bottom = std::clamp(int(anchor.Y + (mapHeight - center.Y) * scale + 1), top, height);
        if (left || top || right < width || bottom < height) std::fill(frame.begin(), frame.end(), sea);
        int span = right - left;
        columns.resize(span);
        for (int x = 0; x < span; ++x)
            columns[x] = At(center.X + (left + x + 0.5f - anchor.X) / scale - 0.5f, mapWidth);

        // When zoomed in, many output rows use the same pair of source rows.
        // Keep the last even and odd rows after horizontal interpolation.
        int cached[] = {-1, -1};
        for (auto& row : rows) row.resize(span);
        for (int y = top; y < bottom; ++y) {
            auto sample = At(center.Y + (y + 0.5f - anchor.Y) / scale - 0.5f, mapHeight);
            for (int row = sample.first; row <= sample.first + 1; ++row) {
                int slot = row % 2;
                if (cached[slot] == row) continue;
                cached[slot] = row;
                const auto* src = source.data() + row * mapWidth;
                auto* dst = rows[slot].data();
                for (int x = 0; x < span; ++x) {
                    auto col = columns[x];
                    dst[x] = Blend(src[col.first], src[col.first + 1], col.weight);
                }
            }
            const auto* a = rows[sample.first % 2].data();
            const auto* b = rows[1 - sample.first % 2].data();
            auto* dst = frame.data() + size_t(y) * width + left;
            for (int x = 0; x < span; ++x) dst[x] = Blend(a[x], b[x], sample.weight);
        }
    }
};


constexpr ARGB ink = 0xff20262c, muted = 0xff66717a, teal = 0xff19796f, white = 0xffffffff;
constexpr ARGB line = 0xffe6eaeb, black = 0xff191d22, coral = 0xffef453c;
constexpr ARGB palette[] = {0xff19467e, 0xff2667ac, 0xff3295c2, 0xff37b6b2, 0xff83ce99, 0xffbbda62, 0xffffd439};
constexpr int bar = 66;
const RectF layers(18, bar + 18, 270, 392);

void Box(Graphics& g, RectF r, ARGB color, float radius = 0) {
    SolidBrush brush(color);
    if (!radius) {
        g.FillRectangle(&brush, r);
        return;
    }
    GraphicsPath p;
    float d = radius * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
    g.FillPath(&brush, &p);
}

void Surface(Graphics& g, RectF r, ARGB color = white) {
    for (int i = 7; i > 0; --i) {
        RectF shadow = r;
        shadow.Inflate(float(i), float(i));
        shadow.Y += 3;
        Box(g, shadow, 0x050d2835, 12.f + i);
    }
    Box(g, r, color, 12);
}

void Dot(Graphics& g, float x, float y, float radius, ARGB color) {
    SolidBrush brush(color);
    g.FillEllipse(&brush, x - radius, y - radius, radius * 2, radius * 2);
}

struct Labels {
    Font body{L"Malgun Gothic", 14, FontStyleRegular, UnitPixel};
    Font strong{L"Malgun Gothic", 14, FontStyleBold, UnitPixel};
    Font heading{L"Malgun Gothic", 17, FontStyleBold, UnitPixel};
    Font caption{L"Malgun Gothic", 12, FontStyleRegular, UnitPixel};
    Font brand{L"Segoe UI", 17, FontStyleBold, UnitPixel};
    Font icon{L"Segoe MDL2 Assets", 18, FontStyleRegular, UnitPixel};

    void Draw(Graphics& g, const std::wstring& text, const Font& font, RectF rect, ARGB color,
              StringAlignment align = StringAlignmentNear, bool wrap = false) const {
        StringFormat format;
        format.SetAlignment(align);
        format.SetLineAlignment(StringAlignmentCenter);
        if (!wrap) format.SetFormatFlags(StringFormatFlagsNoWrap);
        SolidBrush brush(color);
        g.DrawString(text.c_str(), -1, &font, rect, &format, &brush);
    }
};

enum class Action {
    Map, None, Layers, Locate, Fit, Plus, Minus, Display, Progress,
    Stones, Glyph, Puzzles, Player, Follow, Size, Close, Previous, Next
};

struct PuzzleView {
    HWND window = nullptr;
    ULONG_PTR token = 0;
    MapRaster raster;
    Picture photo;
    std::unique_ptr<Labels> fonts;
    MapState state;
    int width = 0, height = 0;
    float zoom = 1, radius = 7;
    PointF center{mapWidth / 2.f, mapHeight / 2.f};
    PointF dragStart, dragCenter;
    bool dragging = false, sizing = false;
    bool showLayers = true, progress = false, puzzles = true, player = true, follow = false;
    std::vector<int> hits;
    int current = 0;
    const PuzzleLocation* location = nullptr;

    bool obelisks = true;
    int stone = -1, page = 0, enlarged = -1;
    bool galleryRight = false;
    PointF overviewCenter;
    float overviewZoom = 1;
    static constexpr int perPage = 9;
    std::vector<int> pending;

    int Remaining(int first, int count) const {
        auto& progress = state.environment.progress;
        auto begin = progress.begin()+first;
        if (std::find(begin,begin+count,Environment::Status::Unknown) != begin+count) return -1;
        return int(std::count(begin,begin+count,Environment::Status::Unsolved));
    }

    void ShowArea(int index) {
        if (enlarged < 0) {
            overviewCenter = center;
            overviewZoom = zoom;
        }
        enlarged = index;
        const auto& area = Environment::reports[index].area;
        center = Pixel({area.x, area.y, 0});
        zoom = 2.4f;
    }

    void LeaveArea() {
        if (enlarged < 0) return;
        enlarged = -1;
        center = overviewCenter;
        zoom = overviewZoom;
    }

    void RefreshGallery() {
        if (stone < 0) return;
        pending.clear();
        auto& ob = Environment::stones[stone];
        for (int i = ob.first; i < ob.first + ob.count; ++i) {
            if (state.environment.progress[i] != Environment::Status::Solved) pending.push_back(i);
        }
        if (enlarged >= 0 && state.environment.progress[enlarged] == Environment::Status::Solved)
            LeaveArea();
        if (enlarged >= 0)
            page = int(std::find(pending.begin(),pending.end(),enlarged)-pending.begin())/perPage;
        else page = std::min(page, Pages()-1);
    }

    int Pages() const { return std::max(1, (int(pending.size())+perPage-1)/perPage); }

    void Navigate(int step) {
        if (stone < 0) {
            if (!hits.empty()) Choose(step);
            return;
        }
        if (!state.environment.glyphs) return;
        if (enlarged >= 0) {
            auto it = std::find(pending.begin(),pending.end(),enlarged);
            int n = int(pending.size());
            int index = (int(it-pending.begin()) + step + n) % n;
            ShowArea(pending[index]);
            page = index/perPage;
        } else page = (page + step + Pages()) % Pages();
        Redraw();
    }

    PointF StonePoint(int i) const { return Screen(Environment::stones[i].position); }

    int StoneAt(PointF p) const {
        if (obelisks) {
            for (int i = 0; i < int(std::size(Environment::stones)); ++i) {
                auto a = StonePoint(i);
                if (std::hypot(p.X-a.X,p.Y-a.Y) <= 17 ||
                    std::hypot(p.X-a.X-13,p.Y-a.Y+14) <= 12) return i;
            }
        }
        return -1;
    }

    RectF Gallery() const {
        float side = std::min({402.f, width/2.f-70, height-bar-166.f});
        return {galleryRight ? width-side-78 : 18, bar+18.f, side, side+130};
    }

    RectF Tile(int slot) const {
        auto r = Gallery();
        float step = (r.Width-20)/3;
        if (enlarged >= 0) return {r.X+14,r.Y+82,r.Width-28,r.Width-28};
        return {r.X+14+step*(slot%3),r.Y+82+step*(slot/3),step-8,step-8};
    }

    int TileAt(PointF p) const {
        if (enlarged >= 0) return Tile(0).Contains(p) ? enlarged : -1;
        for (int k=0; k<perPage && page*perPage+k<int(pending.size()); ++k)
            if (Tile(k).Contains(p)) return pending[page*perPage+k];
        return -1;
    }

    void DrawStones(Graphics& g) const {
        if (!obelisks) return;
        const auto& f = *fonts;
        for (int i=0; i<int(std::size(Environment::stones)); ++i) {
            auto p = StonePoint(i);
            if (p.X < -30 || p.X > width+30 || p.Y < bar-30 || p.Y > height+30) continue;
            auto& ob = Environment::stones[i];
            int left = Remaining(ob.first,ob.count);
            if (i == stone) Dot(g,p.X,p.Y,23,0xfff8c04c);
            Dot(g,p.X,p.Y+2,18,0x55052632);
            Dot(g,p.X,p.Y,17,white);
            Dot(g,p.X,p.Y,15,left==0 ? teal : 0xff192832);
            PointF shape[] = {{p.X,p.Y-10},{p.X+5,p.Y-6},{p.X+6,p.Y+9},
                              {p.X-6,p.Y+9},{p.X-5,p.Y-6}};
            SolidBrush gold(0xffffd683),shade(0xffbc8338);
            g.FillPolygon(&gold,shape,5);
            shape[3].X = p.X;
            g.FillPolygon(&shade,shape,4);
            Dot(g,p.X+13,p.Y-14,11.5f,white);
            Dot(g,p.X+13,p.Y-14,10,left==0 ? teal : 0xffffcc69);
            f.Draw(g,left<0 ? L"?" : std::to_wstring(left),f.caption,
                   {p.X+1,p.Y-25,24,22},left==0 ? white : ink,StringAlignmentCenter);
        }
    }

    void DrawGallery(Graphics& g) const {
        auto& f = *fonts;
        auto& ob = Environment::stones[stone];
        auto r = Gallery();
        Surface(g,r);
        f.Draw(g,std::wstring(ob.name)+L" 오벨리스크",f.heading,{r.X+15,r.Y+4,r.Width-60,40},ink);
        f.Draw(g,L"\uE711",f.icon,{r.GetRight()-44,r.Y+2,42,42},muted,StringAlignmentCenter);
        int left = Remaining(ob.first,ob.count);
        std::wstring subtitle = left < 0 ? L"상태 미확인 문양은 ? 표시" :
            L"미해결 " + std::to_wstring(left) + L" / " + std::to_wstring(ob.count);
        if (state.environment.fromSave) subtitle += L"   ·   최근 저장";
        f.Draw(g,subtitle,f.caption,{r.X+15,r.Y+39,r.Width-30,24},teal);
        auto& icons = state.environment.glyphs;
        if (pending.empty()) {
            f.Draw(g,L"이곳의 환경 퍼즐을 모두 풀었습니다.",f.strong,
                   {r.X+10,r.Y+84,r.Width-20,r.Width-30},teal,StringAlignmentCenter,true);
        }
        if (!pending.empty() && !icons) {
            const bool waiting = state.status == Connection::Waiting;
            Box(g,{r.X+14,r.Y+82,r.Width-28,r.Width-28},0xff162731,9);
            f.Draw(g,L"문양을 불러오는 중",f.heading,
                   {r.X+20,r.Y+r.Width/2, r.Width-40,40},white,StringAlignmentCenter);
            auto help = waiting ? L"설치 경로를 확인하고 있습니다. 다른 드라이브에 설치했다면 게임을 한 번 실행해 주세요." :
                L"처음 한 번은 게임을 저장하고 종료해 주세요. 지도를 열어 두면 문양을 자동으로 저장합니다.";
            f.Draw(g,help,f.body,{r.X+32,r.Y+r.Width/2+40,r.Width-64,100},
                   0xffe3eded,StringAlignmentCenter,true);
            f.Draw(g,L"자동으로 다시 시도합니다.",f.caption,
                   {r.X,r.GetBottom()-66,r.Width,42},teal,StringAlignmentCenter);
            return;
        }
        for (int k=0; k<perPage && page*perPage+k<int(pending.size()); ++k) {
            int index = enlarged >= 0 ? enlarged : pending[page*perPage+k];
            auto tile = Tile(k);
            Box(g,tile,0xff162731,9);
            auto& pixels = (*icons)[index];
            constexpr int n = Environment::iconSize;
            Bitmap glyph(n,n,n*4,PixelFormat32bppPARGB,(BYTE*)pixels.data());
            g.DrawImage(&glyph,RectF(tile.X+6,tile.Y+10,tile.Width-12,tile.Height-14));
            std::wstring face = std::to_wstring(Environment::reports[index].face)+L"면";
            if (state.environment.progress[index]==Environment::Status::Unknown) face+=L" ?";
            f.Draw(g,face,f.caption,{tile.X+5,tile.Y+1,55,17},0xffffd683);
            if (enlarged >= 0) break;
        }
        if (!pending.empty()) {
            auto note = enlarged >= 0 ? L"금색 원 주변을 탐색해 보세요." : L"문양을 눌러 탐색 범위 보기";
            f.Draw(g,note,f.caption,{r.X,r.GetBottom()-75,r.Width,30},muted,StringAlignmentCenter);
        }
        float y = r.GetBottom()-43;
        std::wstring tip = pending.empty() ? L"" : L"1 / 1";
        if (enlarged < 0 && Pages()>1) tip = std::to_wstring(page+1)+L" / "+std::to_wstring(Pages());
        if (enlarged >= 0) tip = L"문양을 눌러 목록으로";
        f.Draw(g,tip,f.caption,{r.X,y,r.Width,40},muted,StringAlignmentCenter);
        if (enlarged >= 0 ? pending.size()>1 : Pages()>1) {
            f.Draw(g,L"‹ 이전",f.strong,{r.X+13,y,65,40},teal);
            f.Draw(g,L"다음 ›",f.strong,{r.GetRight()-78,y,65,40},teal,StringAlignmentFar);
        }
    }

    bool LoadMap() {
        GdiplusStartupInput input;
        if (GdiplusStartup(&token, &input, nullptr) != Ok) return false;
        fonts = std::make_unique<Labels>();
        Picture island;
        island.Load(IDR_ISLAND, RT_RCDATA);
        if (island) raster.Load(island.bitmap.get());
        return !raster.source.empty();
    }

    void Close() {
        photo.Clear();
        fonts.reset();
        if (token) GdiplusShutdown(token);
        token = 0;
    }

    float LeftInset() const {
        if (enlarged >= 0) return galleryRight ? 12 : Gallery().GetRight() + 12;
        return showLayers ? layers.GetRight() + 12 : 12;
    }
    float MapRight() const {
        return enlarged >= 0 && galleryRight ? Gallery().X - 12 : width - 68.f;
    }
    PointF Anchor() const { return {(MapRight() + LeftInset()) / 2, (height + bar) / 2.f}; }
    float Scale() const {
        return zoom * std::max(.01f, std::min((MapRight() - LeftInset()) / mapWidth,
                                               (height - bar - 20.f) / mapHeight));
    }

    static PointF Pixel(const Position& pos) {
        return {origin.X + pos[0] * pixelsPerUnit, origin.Y - pos[1] * pixelsPerUnit};
    }

    PointF Screen(const Position& pos) const {
        auto p = Pixel(pos);
        return Anchor() + PointF((p.X - center.X) * Scale(), (p.Y - center.Y) * Scale());
    }

    const Panel& At(int i) const { return (*state.remaining)[i]; }
    PointF Marker(int i) const { return Screen(At(i).position); }
    void Redraw() const { InvalidateRect(window, nullptr, FALSE); }

    void Dismiss() {
        LeaveArea();
        stone = -1;
        page = 0;
        pending.clear();
        hits.clear();
        location = nullptr;
        photo.Clear();
    }

    void Update(MapState next) {
        if (next == state) return;
        // Remap the open photo by panel ID as solved panels disappear.
        if (!hits.empty() && next.remaining != state.remaining) {
            int selected = At(hits[current]).id;
            std::vector<int> kept;
            int index = -1;
            if (next.remaining) {
                for (int hit : hits) {
                    auto it = std::find_if(next.remaining->begin(), next.remaining->end(),
                        [&](const Panel& p) { return p.id == At(hit).id; });
                    if (it == next.remaining->end()) continue;
                    if (it->id == selected) index = int(kept.size());
                    kept.push_back(int(it - next.remaining->begin()));
                }
            }
            if (index < 0) Dismiss();
            else {
                hits = std::move(kept);
                current = index;
            }
        }
        bool changed = next.environment.progress != state.environment.progress;
        state = std::move(next);
        if (changed) RefreshGallery();
        if (follow && state.player) center = Pixel(*state.player);
        Redraw();
    }

    void ClampCenter() {
        center.X = std::clamp(center.X, 0.f, float(mapWidth));
        center.Y = std::clamp(center.Y, 0.f, float(mapHeight));
    }

    void ZoomAt(PointF pt, float value) {
        float previous = Scale();
        zoom = std::clamp(value, 1.f, 32.f);
        float shift = 1 / previous - 1 / Scale();
        if (!shift) return;
        if (!follow) {
            center.X += (pt.X - Anchor().X) * shift;
            center.Y += (pt.Y - Anchor().Y) * shift;
            ClampCenter();
        }
        if (GetCapture() == window && !sizing) {
            dragStart = pt;
            dragCenter = center;
            dragging = true;
        }
        if (enlarged < 0) Dismiss();
        Redraw();
    }

    void Choose(int step) {
        const int count = int(hits.size());
        current = (current + step + count) % count;
        int id = At(hits[current]).id;
        location = nullptr;
        photo.Clear();
        for (const auto& place : puzzleLocations) {
            if (std::find(place.panelIds.begin(), place.panelIds.end(), id) != place.panelIds.end()) {
                location = &place;
                photo.Load(place.photo, L"PUZZLEPHOTO");
                break;
            }
        }
        Redraw();
    }

    RectF Card() const {
        auto p = Marker(hits[current]);
        bool right = p.X < (width - 60) / 2.f;
        float w = std::min(440.f, width / 2.f - 64);
        float h = std::min(height - bar - 32.f, (w - 32) * 9 / 16 + 184);
        return {right ? width - w - 78 : 18, bar + 18.f, w, h};
    }

    bool LayersVisible() const { return showLayers && enlarged < 0 && (stone < 0 || Gallery().X > layers.GetRight()) && (hits.empty() || Card().X > layers.GetRight()); }

    float DistanceTo(int index, PointF pt) const {
        auto p = Marker(index);
        return std::hypot(p.X - pt.X, p.Y - pt.Y);
    }

    bool OverMarker(PointF pt) const {
        if (enlarged >= 0) return false;
        if (StoneAt(pt) >= 0) return true;
        if (!puzzles || !state.remaining) return false;
        for (int i = 0; i < int(state.remaining->size()); ++i)
            if (DistanceTo(i, pt) <= radius + 4) return true;
        return false;
    }

    void Pick(PointF pt) {
        if (enlarged >= 0) return;
        int index = StoneAt(pt);
        if (index >= 0) {
            Dismiss();
            follow = false;
            stone = index;
            galleryRight = StonePoint(stone).X < (width-60)/2.f;
            RefreshGallery();
            Redraw();
            return;
        }
        if (stone >= 0) {
            Dismiss();
            Redraw();
        }
        if (!puzzles || !state.remaining) return;
        std::vector<std::pair<float, int>> nearby;
        for (int i = 0; i < int(state.remaining->size()); ++i) {
            float distance = DistanceTo(i, pt);
            if (distance <= radius + 4) nearby.emplace_back(distance, i);
        }
        std::sort(nearby.begin(), nearby.end());
        std::vector<int> indices;
        for (const auto& hit : nearby) indices.push_back(hit.second);
        if (indices.empty()) {
            Dismiss();
            Redraw();
        } else if (indices == hits) Choose(1);
        else {
            follow = false;
            hits = std::move(indices);
            current = 0;
            Choose(0);
        }
    }
    RectF LayerButton() const { return {width - 225.f, 13, 95, 40}; }
    RectF LocateButton() const { return {width - 118.f, 13, 100, 40}; }
    RectF FitButton() const { return {width - 62.f, bar + 18.f, 44, 44}; }
    RectF ZoomButtons() const { return {width - 62.f, height - 106.f, 44, 88}; }

    Action Hit(PointF p) const {
        if (p.Y < bar) {
            if (LayerButton().Contains(p)) return Action::Layers;
            if (LocateButton().Contains(p) && state.player) return Action::Locate;
            return Action::None;
        }
        if (stone >= 0 && Gallery().Contains(p)) {
            auto r = Gallery();
            if (p.Y < r.Y+48 && p.X >= r.GetRight()-44) return Action::Close;
            if (!state.environment.glyphs) return Action::None;
            if (p.Y > r.GetBottom()-43 && (enlarged>=0 ? pending.size()>1 : Pages()>1)) {
                if (p.X < r.X+80) return Action::Previous;
                if (p.X > r.GetRight()-80) return Action::Next;
            }
            if (TileAt(p) >= 0) return Action::Glyph;
            return Action::None;
        }
        if (!hits.empty() && Card().Contains(p)) {
            auto r = Card();
            if (p.Y < r.Y + 48 && p.X >= r.GetRight() - 44) return Action::Close;
            if (hits.size() > 1 && p.Y > r.GetBottom() - 42)
                return p.X < r.X + r.Width / 2 ? Action::Previous : Action::Next;
            return Action::None;
        }
        if (FitButton().Contains(p)) return Action::Fit;
        if (ZoomButtons().Contains(p)) return p.Y < height - 62 ? Action::Plus : Action::Minus;
        if (LayersVisible() && layers.Contains(p)) {
            float y = p.Y - layers.Y;
            if (y < 48 && p.X > layers.GetRight() - 44) return Action::Layers;
            if (y >= 48 && y < 90) return p.X < layers.X + 135 ? Action::Display : Action::Progress;
            if (!progress) {
                if (y >= 98 && y < 136) return Action::Puzzles;
                if (y >= 136 && y < 174) return Action::Player;
                if (y >= 174 && y < 212) return Action::Follow;
                if (y >= 212 && y < 250) return Action::Stones;
                if (y >= 283 && y < 311) return Action::Size;
            }
            return Action::None;
        }
        return Action::Map;
    }

    void SetRadius(float x) {
        radius = 4 + 8 * std::clamp((x - layers.X - 22) / 226, 0.f, 1.f);
        Redraw();
    }

    void Activate(Action action, PointF p = {}) {
        switch (action) {
        case Action::Map:
            dragStart = p;
            dragCenter = center;
            dragging = sizing = false;
            SetCapture(window);
            return;
        case Action::Size:
            sizing = true;
            SetCapture(window);
            SetRadius(p.X);
            return;
        case Action::None: return;
        case Action::Plus: ZoomAt(Anchor(), zoom * 1.35f); return;
        case Action::Minus: ZoomAt(Anchor(), zoom / 1.35f); return;
        case Action::Previous: Navigate(-1); return;
        case Action::Next: Navigate(1); return;
        case Action::Stones: obelisks = !obelisks; break;
        case Action::Glyph:
            if (enlarged >= 0) LeaveArea();
            else if (int index = TileAt(p); index >= 0) ShowArea(index);
            Redraw();
            return;
        case Action::Layers: showLayers = !LayersVisible(); break;
        case Action::Display: progress = false; break;
        case Action::Progress: progress = true; break;
        case Action::Puzzles: puzzles = !puzzles; break;
        case Action::Player:
            player = !player;
            if (!player) follow = false;
            break;
        case Action::Fit:
            LeaveArea();
            follow = false;
            center = {mapWidth / 2.f, mapHeight / 2.f};
            zoom = 1;
            break;
        case Action::Follow:
            follow = !follow;
            if (!follow) break;
            [[fallthrough]];
        case Action::Locate:
            LeaveArea();
            player = true;
            if (state.player) {
                center = Pixel(*state.player);
                zoom = std::max(zoom, 3.f);
            }
            break;
        case Action::Close: break;
        }
        Dismiss();
        Redraw();
    }

    void Move(PointF p) {
        if (sizing) return SetRadius(p.X);
        float dx = p.X - dragStart.X, dy = p.Y - dragStart.Y;
        if (!dragging && std::abs(dx) + std::abs(dy) <= 4) return;
        dragging = true;
        follow = false;
        center = {dragCenter.X - dx / Scale(), dragCenter.Y - dy / Scale()};
        ClampCenter();
        if (enlarged < 0) Dismiss();
        Redraw();
    }
    void DrawChrome(Graphics& g) const {
        auto& f = *fonts;
        Box(g, {0,0,float(width),bar}, white);
        Box(g, {0,bar - 1,float(width),1}, line);
        // Folded map and folder in the breadcrumb.
        SolidBrush logo(teal);
        for (int i = 0; i < 3; ++i) {
            int x = 22 + i * 7, y = 26 - (i % 2) * 3, d = i % 2 ? 3 : -3;
            Point fold[] = {{x,y}, {x+5,y+d}, {x+5,y+d+16}, {x,y+16}};
            g.FillPolygon(&logo, fold, 4);
        }
        f.Draw(g, L"The Witness", f.brand, {53,0,114,bar}, muted);
        f.Draw(g, L"/", f.body, {168,0,20,bar}, 0xffa0aaaf);
        Box(g, {194,26,9,7}, muted, 2);
        Box(g, {194,28,18,12}, muted, 3);
        std::wstring count = state.remaining ? std::to_wstring(state.remaining->size()) : L"–";
        if (state.unknown) count = count == L"0" ? L"–" : count + L"+";
        f.Draw(g, L"미해결 패널  (" + count + L")", f.strong, {220,0,165,bar}, ink);

        if (width >= 920) {
            int left = Remaining(0,Environment::total);
            std::wstring n = left < 0 ? L"–" : std::to_wstring(left);
            f.Draw(g,L"미해결 환경 퍼즐  ("+n+L")",f.strong,{365,0,163,bar},teal);
        }

        std::wstring status = L"게임 실행 대기 중";
        switch (state.status) {
        case Connection::Live: status = state.player ? L"게임 연결됨" : L"내 위치 확인 중"; break;
        case Connection::Loading: status = L"게임 로딩 중"; break;
        case Connection::AccessDenied: status = L"읽기 권한 없음"; break;
        case Connection::Unavailable: status = L"연결 재시도 중"; break;
        case Connection::Waiting: if (state.environment.fromSave) status = L"환경 · 최근 저장"; break;
        }
        if (state.unknown) status = std::to_wstring(state.unknown) + L"개 확인 중";
        Dot(g, width - 365.f, 33, 4.5f, state.player && !state.unknown ? 0xff20a881 : 0xffd49a39);
        f.Draw(g, status, f.body, {width - 355.f,0,125,bar}, muted);
        auto button = [&](RectF r, LPCWSTR icon, LPCWSTR text, ARGB bg, ARGB fg) {
            Box(g, r, bg, 10);
            f.Draw(g, icon, f.icon, {r.X + 10,r.Y,24,r.Height}, fg, StringAlignmentCenter);
            f.Draw(g, text, f.strong, {r.X + 38,r.Y,r.Width - 40,r.Height}, fg);
        };
        button(LayerButton(), L"\uE81E", L"레이어", LayersVisible() ? 0xffe3f2ef : 0xfff3f4f5, LayersVisible() ? teal : ink);
        button(LocateButton(), L"\uE81D", L"내 위치", state.player ? teal : 0xffe8ebed, state.player ? white : muted);

        auto fit = FitButton(), z = ZoomButtons();
        Surface(g, fit, black);
        f.Draw(g, L"\uE740", f.icon, fit, white, StringAlignmentCenter);
        Surface(g, z, black);
        Box(g, {z.X,z.Y + 44,44,1}, 0xff43494e);
        f.Draw(g, L"\uE710", f.icon, {z.X,z.Y,44,44}, white, StringAlignmentCenter);
        f.Draw(g, L"\uE738", f.icon, {z.X,z.Y+44,44,44}, white, StringAlignmentCenter);
    }

    void DrawLayers(Graphics& g) const {
        auto& f = *fonts;
        Surface(g, layers);
        float x = layers.X, y = layers.Y;
        f.Draw(g, L"\uE81E", f.icon, {x + 18,y + 2,26,48}, muted);
        f.Draw(g, L"레이어", f.heading, {x + 46,y + 2,135,48}, ink);
        f.Draw(g, L"\uE711", f.icon, {x + 223,y + 2,44,48}, muted, StringAlignmentCenter);
        f.Draw(g, L"지도 표시", f.strong, {x,y+48,135,40}, progress ? muted : teal, StringAlignmentCenter);
        f.Draw(g, L"진행 상황", f.strong, {x+135,y+48,135,40}, progress ? teal : muted, StringAlignmentCenter);
        Box(g, {x,y+89,270,1}, line);
        Box(g, {x + (progress ? 169 : 34),y+87,67,3}, teal);
        x += 20;
        if (progress) {
            f.Draw(g, L"일반 퍼즐 해결", f.strong, {x,y+106,108,26}, ink);
            float fraction = 0;
            std::wstring solved = L"–";
            if (state.remaining && state.total && !state.unknown) {
                size_t done = state.total - state.remaining->size();
                fraction = float(done) / state.total;
                solved = std::to_wstring(done) + L" / " + std::to_wstring(state.total);
            }
            f.Draw(g, solved, f.brand, {x+105,y+106,125,26}, teal, StringAlignmentFar);
            Box(g, {x,y+147,230,7}, line, 3);
            if (fraction > 0) Box(g, {x,y+147,230*fraction,7}, teal);
            f.Draw(g, L"현재 좌표", f.strong, {x,y+175,230,26}, ink);
            std::wostringstream coords;
            if (state.player) {
                auto& pos = *state.player;
                coords << std::fixed << std::setprecision(1) << L"X  " << pos[0] << L"    Y  " << pos[1] << L"    Z  " << pos[2];
            } else coords << L"위치를 기다리는 중";
            f.Draw(g, coords.str(), f.caption, {x,y+205,230,28}, muted);
            Box(g, {x,y+249,230,1}, line);
            int left = Remaining(0,Environment::total);
            f.Draw(g,L"환경 퍼즐 해결",f.strong,{x,y+263,115,26},ink);
            auto n = left < 0 ? L"–" : std::to_wstring(Environment::total-left)+L" / 135";
            f.Draw(g,n,f.brand,{x+115,y+263,115,26},teal,StringAlignmentFar);
            Box(g, {x,y+300,230,7}, line, 3);
            if (left>=0) Box(g,{x,y+300,230.f*(Environment::total-left)/Environment::total,7},teal);
            f.Draw(g,L"오벨리스크를 누르면 남은 환경 퍼즐의 문양을 볼 수 있습니다.",f.body,
                   {x,y+318,232,62},muted,StringAlignmentNear,true);
            return;
        }
        auto toggle = [&](float cy, bool on, LPCWSTR label) {
            Box(g, {x,cy-9,32,18}, on ? teal : 0xffc4c9cd, 9);
            Dot(g, x + (on ? 23 : 9), cy, 6.6f, white);
            f.Draw(g, label, f.body, {x+45,cy-18,162,36}, ink);
        };
        toggle(y+117, puzzles, L"미해결 패널");
        toggle(y+155, player, L"내 위치");
        toggle(y+193, follow, L"내 위치 따라가기");
        Dot(g, x+220, y+117, 6, palette[1]);
        Dot(g, x+220, y+155, 6, coral);
        toggle(y+231, obelisks, L"오벨리스크");
        Dot(g,x+220,y+231,7,0xff192832);
        Dot(g,x+220,y+231,4,0xffffcc69);
        Box(g, {x,y+254,230,1}, line);
        f.Draw(g, L"표시 크기", f.strong, {x,y+260,165,28}, ink);
        f.Draw(g, std::to_wstring(int(std::round(radius*2))) + L" px", f.caption, {x+160,y+260,70,28}, muted, StringAlignmentFar);
        float value = 226 * (radius - 4) / 8;
        Box(g, {x+2,y+296,226,3}, line);
        Box(g, {x+2,y+296,value,3}, teal);
        Dot(g, x+2+value, y+297, 8, teal);
        Dot(g, x+2+value, y+297, 6, white);
        f.Draw(g, L"내 위치에서의 거리", f.strong, {x,y+312,230,28}, ink);
        for (int i = 0; i < 7; ++i) Box(g, {x+33*i,y+346,31,7}, palette[i]);
        f.Draw(g, L"가까운 퍼즐", f.caption, {x,y+354,110,26}, muted);
        f.Draw(g, L"먼 퍼즐", f.caption, {x+110,y+354,120,26}, muted, StringAlignmentFar);
    }

    void DrawCard(Graphics& g) const {
        const auto& panel = At(hits[current]);
        auto& f = *fonts;
        auto r = Card();
        float x = r.X + 16, y = r.Y, w = r.Width - 32, h = r.Height - 184;
        Surface(g, r);
        std::wstring name(panel.name.begin(), panel.name.end());
        f.Draw(g, name, f.brand, {x,y+3,w-28,46}, ink, StringAlignmentNear, true);
        f.Draw(g, L"\uE711", f.icon, {r.GetRight()-44,y+2,42,42}, muted, StringAlignmentCenter);
        f.Draw(g, Coordinates(panel), f.caption, {x,y+48,w,22}, muted);
        if (photo) {
            auto image = photo.bitmap.get();
            float scale = std::min(w / image->GetWidth(), h / image->GetHeight());
            float iw = image->GetWidth() * scale, ih = image->GetHeight() * scale;
            g.DrawImage(image, RectF(x + (w-iw)/2, y+76 + (h-ih)/2, iw, ih));
        } else f.Draw(g, L"장소 사진 없음", f.body, {x,y+76,w,h}, muted, StringAlignmentCenter);
        f.Draw(g, location ? location->directions : L"좌표를 확인하세요.", f.body,
            {x,r.GetBottom()-105,w,62}, ink, StringAlignmentNear, true);
        float bottom = r.GetBottom()-42;
        Box(g, {x,bottom,w,1}, line);
        if (hits.size() > 1) {
            auto number = std::to_wstring(current + 1) + L" / " + std::to_wstring(hits.size());
            f.Draw(g, L"‹  이전", f.strong, {x,bottom,80,42}, teal);
            f.Draw(g, number, f.body, {x,bottom,w,42}, ink, StringAlignmentCenter);
            f.Draw(g, L"다음  ›", f.strong, {x+w-80,bottom,80,42}, teal, StringAlignmentFar);
        } else f.Draw(g, L"지도를 누르거나 Esc 키로 닫기", f.caption, {x,bottom,w,42}, muted);
    }

    void DrawArea(Graphics& g) const {
        const auto& area = Environment::reports[enlarged].area;
        auto p = Screen({area.x, area.y, 0});
        float r = area.radius * pixelsPerUnit * Scale();
        RectF bounds(p.X-r, p.Y-r, 2*r, 2*r);
        SolidBrush tint(0x42ffcf49);
        Pen contrast(0xb3453217, 6.f);
        Pen ring(0xffffd563, 3.f);
        g.FillEllipse(&tint, bounds);
        g.DrawEllipse(&contrast, bounds);
        g.DrawEllipse(&ring, bounds);
    }

    void DrawMarkers(Graphics& g) const {
        int selected = hits.empty() ? -1 : hits[current];
        auto draw = [&](int i) {
            auto p = Marker(i);
            if (p.X < -20 || p.Y < bar-20 || p.X > width+20 || p.Y > height+20) return;
            int shade = 1;
            if (state.player) {
                const auto& pos = At(i).position;
                auto& me = *state.player;
                float distance = std::hypot(pos[0] - me[0], pos[1] - me[1]);
                shade = std::min(6, int(distance / 45));
            }
            if (i == selected) Dot(g, p.X, p.Y, radius + 5, ink);
            Dot(g, p.X, p.Y + 1, radius + 2, 0x49002840);
            Dot(g, p.X, p.Y, radius + 1.5f, white);
            Dot(g, p.X, p.Y, radius, palette[shade]);
        };
        if (enlarged >= 0) DrawArea(g);
        else if (puzzles && state.remaining) {
            for (int i = 0; i < int(state.remaining->size()); ++i)
                if (i != selected) draw(i);
            if (selected >= 0) draw(selected);
        }
        if (enlarged < 0) DrawStones(g);
        if (player && state.player) {
            auto p = Screen(*state.player);
            Dot(g, p.X, p.Y, 24, 0x47ed312a);
            Dot(g, p.X, p.Y, 13, 0x660d253c);
            Dot(g, p.X, p.Y, 12, white);
            Dot(g, p.X, p.Y, 9, coral);
            Dot(g, p.X, p.Y, 3, white);
        }
    }

    void Paint(HDC dc) {
        if (width <= 0 || height <= bar || raster.source.empty()) return;
        raster.Render(width, height, center, Anchor(), Scale());
        auto* pixels = reinterpret_cast<BYTE*>(raster.frame.data());
        Bitmap frame(width, height, width * 4, PixelFormat32bppPARGB, pixels);
        Graphics g(&frame);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        DrawMarkers(g);
        DrawChrome(g);
        if (LayersVisible()) DrawLayers(g);
        if (!hits.empty()) DrawCard(g);
        if (stone >= 0) DrawGallery(g);
        g.Flush(FlushIntentionSync);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
        SetDIBitsToDevice(dc, 0, 0, width, height, 0, 0, 0, height, pixels, &info, DIB_RGB_COLORS);
    }
};

PuzzleView view;
} // namespace

void UpdateMap(MapState state) {
    view.Update(std::move(state));
}

LRESULT CALLBACK MapWindow(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    PointF p{float(GET_X_LPARAM(lp)), float(GET_Y_LPARAM(lp))};
    switch (msg) {
    case WM_CREATE:
        view.window = window;
        if (view.LoadMap()) return 0;
        view.Close();
        return -1;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {800, 540};
        return 0;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            view.width = LOWORD(lp);
            view.height = HIWORD(lp);
            view.Redraw();
        }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        view.Paint(dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        view.Activate(view.Hit(p), p);
        return 0;
    case WM_MOUSEMOVE:
        if (GetCapture() == window && (wp & MK_LBUTTON)) view.Move(p);
        else {
            auto action = view.Hit(p);
            if (action == Action::Map ? view.OverMarker(p) : action != Action::None)
                SetCursor(LoadCursor(nullptr, IDC_HAND));
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == window) {
            bool pick = !view.sizing && !view.dragging;
            ReleaseCapture();
            if (pick) view.Pick(view.dragStart);
        }
        return 0;
    case WM_CAPTURECHANGED:
        view.sizing = view.dragging = false;
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(window, &pt);
        PointF cursor{float(pt.x),float(pt.y)};
        if (view.stone >= 0 && view.Gallery().Contains(cursor)) {
            view.Navigate(GET_WHEEL_DELTA_WPARAM(wp)>0 ? -1 : 1);
        } else if (view.Hit(cursor) == Action::Map && !view.sizing) {
            float steps = float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
            view.ZoomAt(cursor, view.zoom * std::pow(1.35f, steps));
        }
        return 0;
    }
    case WM_RBUTTONDOWN: view.Activate(Action::Fit); return 0;
    case WM_KEYDOWN:
        switch (wp) {
        case VK_ESCAPE: view.Activate(Action::Close); break;
        case VK_LEFT: view.Activate(Action::Previous); break;
        case VK_RIGHT: view.Activate(Action::Next); break;
        case VK_HOME: view.Activate(Action::Fit); break;
        case VK_OEM_PLUS: case VK_ADD: view.Activate(Action::Plus); break;
        case VK_OEM_MINUS: case VK_SUBTRACT: view.Activate(Action::Minus); break;
        case 'O': view.Activate(Action::Stones); break;
        case 'L': view.Activate(Action::Layers); break;
        case VK_SPACE: if (view.state.player) view.Activate(Action::Locate); break;
        }
        return 0;
    case WM_DESTROY:
        view.Close();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wp, lp);
}
