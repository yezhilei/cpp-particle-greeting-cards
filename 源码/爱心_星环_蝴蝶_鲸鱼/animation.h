#pragma once
#include <string_view>

constexpr float Pi = 3.14159265f;
constexpr float Tau = 2.0f * Pi;
struct Point { float x, y, z; };
enum class Part { Shape, Ring, Wing, Body };

struct Particle {
    Point point;
    float fromX, fromY, delay, size, phase;
    int color;
    Part part;
};

struct SkyLight { float x, y, size, phase, speed; int color; };
struct Projected { float x, y, z, radius, opacity; int color; };

class Scene {
public:
    Scene() {
        generate();
        front.reserve(particles.size());
        for (int i = 0; i < 150; ++i) {
            sky.push_back({unit(), unit(), .58f + 1.35f * unit(), Tau * unit(), .6f + 1.6f * unit(), i % 4});
        }
    }

    ~Scene() {
        for (const auto font : fonts) if (font) DeleteObject(font);
    }

    bool render(int width, int height, float seconds, const Greeting& greeting) {
        const bool resized = width != surface.width || height != surface.height;
        if (!surface.resize(width, height)) return false;
        if (resized) prepare();
        GdiFlush();
        std::memcpy(surface.pixels, background.data(), background.size() * sizeof(Pixel));
        drawSky(seconds);
        drawParticles(seconds);
        drawGreeting(greeting);
        return true;
    }

    Surface surface;

private:
    float unit() { return std::generate_canonical<float, 24>(random); }

    void add(Point position, int color, Part part, float size = 1.0f) {
        particles.push_back({position, unit(), unit(), unit() * .55f, size * (.61f + unit() * 1.15f), unit() * Tau, color, part});
    }

    void generate() {
        particles.reserve(3700);
        switch (CurrentTheme.type) {
        case Theme::Heart: makeHeart(); break;
        case Theme::Orbit: makeOrbit(); break;
        case Theme::Butterfly: makeButterfly(); break;
        case Theme::Whale: makeWhale(); break;
        }
    }

    // 心形曲线给出外缘。平方根分布让内部粒子的密度更均匀。
    void makeHeart() {
        for (int index = 0; index < 3100; ++index) {
            const float angle = unit() * Tau;
            const float sine = std::sin(angle);
            const float scale = std::sqrt(unit());
            const float thickness = (1.0f - scale * scale) * (unit() - .5f) * .74f;
            const float x = .88f * sine * sine * sine;
            const float y = -(13 * std::cos(angle) - 5 * std::cos(2 * angle) - 2 * std::cos(3 * angle) - std::cos(4 * angle)) / 19.0f;
            const int color = index % 43 == 0 ? 3 : scale > .84f ? 2 : index % 3 == 0 ? 0 : 1;
            add({x * scale, y * scale - .095f, thickness}, color, Part::Shape);
        }
        // 三条玫瑰金缎带绕过心尖，在不同深度交会。
        for (int strand=0; strand<3; ++strand) {
            for (int i=0; i<=240; ++i) {
                const float t=i/240.f, a=.22f+t*(Tau-.44f);
                const float s=std::sin(a), inset=.63f+strand*.085f+.073f*std::sin(2*a+strand*.6f);
                const float h=-(13*std::cos(a)-5*std::cos(2*a)-2*std::cos(3*a)-std::cos(4*a))/19;
                add({inset*.88f*s*s*s,inset*h-.095f,.15f+.09f*std::cos(a)},
                    strand==1 ? 3 : 2,Part::Shape,.68f+.43f*std::sin(Pi*t));
            }
        }
        for (int index = 0; index < 320; ++index) {
            const float angle = index * Tau / 320.0f;
            const float sine = std::sin(angle);
            const float x = .88f * sine * sine * sine;
            const float y = -(13 * std::cos(angle) - 5 * std::cos(2 * angle) - 2 * std::cos(3 * angle) - std::cos(4 * angle)) / 19.0f;
            const float variance = .96f + .08f * unit();
            add({x * variance, y * variance - .095f, (unit() - .5f) * .11f}, index % 8 == 0 ? 3 : 2, Part::Shape, 1.08f);
        }
    }

    // 均匀采样球面，再给星环独立的半径和角速度。
    void makeOrbit() {
        constexpr float globe = .47f;
        for (int index = 0; index < 2030; ++index) {
            const float latitude = 2 * unit() - 1;
            const float angle = unit() * Tau;
            const float radius = globe * std::sqrt(1.0f - latitude * latitude);
            const float stripe = std::sin(latitude * 24.0f + .7f * std::cos(angle * 3.0f));
            const int color = stripe > .55f ? 2 : stripe > -.46f ? 1 : 0;
            add({radius * std::cos(angle), globe * latitude, radius * std::sin(angle)}, color, Part::Shape);
        }
        for (int index = 0; index < 1420; ++index) {
            const float angle = unit() * Tau;
            const float radius = (index % 4 == 0 ? .85f : index % 3 == 0 ? .71f : .61f) + unit() * .08f;
            add({radius * std::cos(angle), (unit() - .5f) * .048f, radius * std::sin(angle)}, index % 7 == 0 ? 2 : 3, Part::Ring, .87f);
        }
    }

    static Point curve(Point a, Point b, Point c, Point d, float t) {
        const float u = 1.0f - t;
        return {u*u*u*a.x + 3*u*u*t*b.x + 3*u*t*t*c.x + t*t*t*d.x,
                u*u*u*a.y + 3*u*u*t*b.y + 3*u*t*t*c.y + t*t*t*d.y, 0};
    }

    static bool insideOutline(const std::vector<Point>& outline, float x, float y) {
        bool inside = false;
        for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
            const Point& a = outline[i];
            const Point& b = outline[j];
            if ((a.y > y) != (b.y > y) && x < a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y)) inside = !inside;
        }
        return inside;
    }

    void makeWhale() {
        // 按鼻尖、背部、尾鳍和腹部的顺序闭合轮廓，再把粒子撒在轮廓里面。
        struct Arc { Point start, first, second, end; };
        constexpr Arc body[] = {
            {{-.94f,-.07f,0},{-.87f,-.23f,0},{-.65f,-.32f,0},{-.44f,-.32f,0}},
            {{-.44f,-.32f,0},{-.13f,-.36f,0},{ .10f,-.21f,0},{ .38f,-.14f,0}},
            {{ .38f,-.14f,0},{ .51f,-.10f,0},{ .63f,-.105f,0},{ .69f,-.16f,0}},
            {{ .69f,-.16f,0},{ .76f,-.24f,0},{ .82f,-.44f,0},{ .94f,-.46f,0}},
            {{ .94f,-.46f,0},{ .99f,-.34f,0},{ .86f,-.23f,0},{ .87f,-.17f,0}},
            {{ .87f,-.17f,0},{ .94f,-.18f,0},{1.05f,-.12f,0},{1.10f, .024f,0}},
            {{1.10f, .024f,0},{ .97f, .046f,0},{ .85f, .028f,0},{ .73f,-.025f,0}},
            {{ .73f,-.025f,0},{ .51f, .027f,0},{ .26f, .13f,0},{ .13f, .20f,0}},
            {{ .13f, .20f,0},{-.12f, .32f,0},{-.45f, .28f,0},{-.69f, .20f,0}},
            {{-.69f, .20f,0},{-.87f, .15f,0},{-1.00f, .047f,0},{-.94f,-.07f,0}}
        };
        std::vector<Point> outline;
        outline.reserve(240);
        for (const auto& arc : body) {
            for (int step = 0; step < 24; ++step) {
                const Point edge = curve(arc.start, arc.first, arc.second, arc.end, step / 24.0f);
                outline.push_back(edge);
                add({edge.x + .024f*(unit()-.5f), edge.y + .022f*(unit()-.5f), -.035f}, edge.y > -.08f ? 2 : 1, Part::Shape);
            }
        }
        for (int attempt = 0, placed = 0; attempt < 17000 && placed < 2740; ++attempt) {
            const float x = -1.0f + unit() * 2.13f;
            const float y = -.48f + unit() * .81f;
            const float eyeX = x + .65f, eyeY = y + .07f;
            if (eyeX*eyeX + eyeY*eyeY < .046f*.046f || !insideOutline(outline, x, y)) continue;
            const float band = std::sin(x * 26.0f + y * 42.0f) * .025f;
            const int shade = y > .088f + band ? 2 : y > -.14f + band ? 1 : 0;
            add({x, y, (unit() - .5f) * .20f}, shade, Part::Shape);
            ++placed;
        }

        // 胸鳍略往后扫，浅色粒子勾勒鱼鳍和腹部细纹。
        for (int i = 0; i < 220; ++i) {
            const float t = unit(), across = unit();
            const Point top = curve({-.20f,.12f,0},{-.06f,.19f,0},{ .26f,.38f,0},{ .31f,.45f,0}, t);
            const Point bottom = curve({-.20f,.12f,0},{-.15f,.31f,0},{ .10f,.53f,0},{ .31f,.45f,0}, t);
            add({top.x + (bottom.x - top.x)*across, top.y + (bottom.y - top.y)*across, .24f}, i % 6 == 0 ? 2 : 1, Part::Shape);
        }
        for (int row = 0; row < 4; ++row) {
            const float offset = row * .022f;
            for (int i = 0; i < 24; ++i) {
                const Point stripe = curve({-.85f,.072f+offset,.25f},{-.70f,.126f+offset,.25f},
                                           {-.59f,.165f+offset,.25f},{-.36f,.172f+offset,.25f}, i / 24.0f);
                add({stripe.x, stripe.y, .25f}, 2, Part::Shape, .73f);
            }
        }
        // 水面投下的光纹裁到鲸背内部，随尾部一起摆动。
        for (int band=0; band<7; ++band) {
            for (int step=0; step<54; ++step) {
                const float t=step/53.f;
                const float x=-.76f+band*.19f+t*.23f+.026f*std::sin(t*Tau);
                const float y=-.34f+t*.27f+.018f*std::cos(x*14);
                if (insideOutline(outline,x,y)) add({x,y,.19f},band%3==0 ? 2 : 1,Part::Shape,.92f);
            }
        }
        for (int i = 0; i < 14; ++i) {
            const float angle = i * Tau / 14.0f;
            add({-.65f + .017f*std::cos(angle), -.07f + .015f*std::sin(angle), .35f}, 3, Part::Shape, 1.05f);
        }
    }

    // 每侧用两组贝塞尔曲线塑造上下翅，再镜像得到完整轮廓。
    void makeButterfly() {
        const Point upperRoot{.03f, -.07f, 0}, upperTip{.88f, -.36f, 0};
        const Point lowerRoot{.03f, .065f, 0}, lowerTip{.61f, .46f, 0};
        for (int index = 0; index < 3200; ++index) {
            const bool lowerWing = index % 5 >= 3;
            const float segment = 2 * unit();
            Point edge;
            if (lowerWing) {
                edge = segment < 1 ? curve(lowerRoot, {.35f, .05f, 0}, {.76f, .14f, 0}, lowerTip, segment)
                                   : curve(lowerTip, {.67f, .76f, 0}, {.24f, .81f, 0}, lowerRoot, segment - 1);
            } else {
                edge = segment < 1 ? curve(upperRoot, {.16f, -.62f, 0}, {.49f, -.97f, 0}, upperTip, segment)
                                   : curve(upperTip, {1.02f, -.06f, 0}, {.36f, .065f, 0}, upperRoot, segment - 1);
            }
            const Point root = lowerWing ? lowerRoot : upperRoot;
            const float inside = index % 6 == 0 ? .94f + .06f * unit() : std::sqrt(unit());
            const float sign = index % 2 == 0 ? 1.0f : -1.0f;
            const float x = root.x + (edge.x - root.x) * inside;
            const float y = root.y + (edge.y - root.y) * inside;
            const float vein = std::sin(std::atan2(y - root.y, x) * 38.0f + x * 3.0f);
            const int color = index % 43 == 0 ? 3 : inside > .93f ? 2 : vein > .5f ? 1 : 0;
            add({sign * x, y, (unit() - .5f) * .038f}, color, Part::Wing);
        }
        // 镜像生成翅脉和金色眼斑，再由拍翼变换统一投影。
        for (float sign : {-1.f,1.f}) {
            constexpr Point tips[]={{.49f,-.56f,0},{.73f,-.53f,0},{.82f,-.34f,0},
                                    {.54f,.32f,0},{.54f,.50f,0},{.40f,.54f,0}};
            for (const Point tip : tips) {
                const float rootY=tip.y<0 ? -.065f : .075f;
                for(int i=0; i<62; ++i) {
                    const float t=i/61.f;
                    add({sign*(.04f+(tip.x-.04f)*t),rootY+(tip.y-rootY)*t-.065f*std::sin(Pi*t),.055f},
                        2,Part::Wing,.77f);
                }
            }
            for (int spot=0; spot<5; ++spot) {
                const float cx=.32f+spot*.096f, cy=-.44f-.092f*std::sin(spot*Pi/4);
                for(int i=0; i<27; ++i) {
                    const float a=Tau*i/27.f;
                    add({sign*(cx+.032f*std::cos(a)),cy+.046f*std::sin(a),.062f},3,Part::Wing,.94f);
                }
            }
        }
        for (int index = 0; index < 128; ++index) {
            const float t = unit();
            add({(unit() - .5f) * (.023f + .049f * std::sin(Pi * t)), -.32f + t * .72f, .02f}, index % 7 == 0 ? 3 : 1, Part::Body, .96f);
        }
        for (int index = 0; index < 56; ++index) {
            const float t = (index / 2) / 27.0f;
            const float sign = index % 2 == 0 ? 1.0f : -1.0f;
            add({sign * .21f * t * t, -.30f - .24f * t, .055f}, 3, Part::Body, .77f);
        }
    }

    void prepare() {
        const int width = surface.width, height = surface.height;
        narrow = static_cast<float>(width) / height < 1.25f;
        centerX = width * (narrow ? .50f : .345f);
        centerY = height * (narrow ? .33f : .49f);
        extent = narrow ? std::min(width * .438f, height * .275f) : std::min(width * .274f, height * .60f);
        pixelScale = std::clamp(extent / 307.0f, .72f, 2.1f);
        background.resize(static_cast<std::size_t>(width) * height);
        const auto base = CurrentTheme.background;
        const auto haze = CurrentTheme.haze;
        for (int y = 0; y < height; ++y) {
            const float fy = (y - centerY) / std::max(1.0f, extent);
            for (int x = 0; x < width; ++x) {
                const float fx = (x - centerX) / std::max(1.0f, extent);
                const float halo = std::max(0.0f, 1.0f - fx*fx*.30f - fy*fy*.44f);
                const float diagonal = CurrentTheme.type == Theme::Orbit ? std::max(0.0f, 1.0f - std::abs(fy + fx*.37f)*2.85f) * .17f : 0.0f;
                const float water = CurrentTheme.type == Theme::Whale ? std::max(0.0f, std::cos((fx + fy*.24f)*6.0f)) * std::clamp(-fy*.11f, 0.0f, .15f) : 0.0f;
                const float light = halo * halo * .65f + diagonal + water;
                const int grain = (static_cast<unsigned>(x) * 2579u + static_cast<unsigned>(y) * 1979u) % 13u > 8u;
                background[static_cast<std::size_t>(y) * width + x] = pack({base.r + static_cast<int>(haze.r * light) + grain,
                                                                          base.g + static_cast<int>(haze.g * light) + grain,
                                                                          base.b + static_cast<int>(haze.b * light) + grain});
            }
        }
        for (const auto font : fonts) if (font) DeleteObject(font);
        if constexpr (CurrentTheme.type == Theme::Orbit) prepareGlobe();
        const int heading = static_cast<int>(std::clamp(width * (narrow ? .088f : .057f), 33.0f, 100.0f));
        fonts = {makeFont(heading, L"SimSun", FW_BOLD),
                 makeFont(static_cast<int>(std::max(16.0f, 21.0f * pixelScale)), L"Microsoft YaHei UI", FW_NORMAL),
                 makeFont(static_cast<int>(std::max(14.0f, 15.0f * pixelScale)), L"Microsoft YaHei UI", FW_NORMAL)};
    }

    static HFONT makeFont(int height, const wchar_t* face, int weight) {
        return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    }

    void drawSky(float seconds) {
        for (const auto& light : sky) {
            const float x = (light.x + .013f * std::sin(seconds * .32f + light.phase)) * surface.width;
            const float y = light.y * surface.height;
            const float wave = .5f + .5f * std::sin(seconds * light.speed + light.phase);
            const float pulse = wave * wave * wave * wave;
            const float size = std::max(.75f, light.size * pixelScale);
            const auto tint = CurrentTheme.particle[light.color];
            surface.light(x, y, size * 3.7f, tint, pulse * .13f);
            surface.light(x, y, size, tint, .11f + pulse * .42f);
        }
        if constexpr (CurrentTheme.type == Theme::Whale) {
            for (std::size_t index = 0; index < 38; ++index) {
                const auto& bubble = sky[index];
                const float cycle = std::fmod(bubble.y + seconds * (.035f + bubble.speed*.016f), 1.0f);
                const float y = (.87f - cycle * .80f) * surface.height;
                const float x = centerX + (2.0f * bubble.x - 1.0f + .083f * std::sin(bubble.phase + cycle*6)) * extent;
                const float radius = (1.0f + 1.12f * bubble.size) * pixelScale;
                const float opacity = .42f * std::sin(cycle * Pi);
                for (int side = 0; side < 9; ++side) {
                    const float angle = side * Tau / 9.0f;
                    surface.light(x + radius * std::cos(angle), y + radius * std::sin(angle), .85f,
                                  CurrentTheme.particle[2], opacity * (.65f + .28f * std::cos(angle)));
                }
            }
        }
    }

    // 晨昏线由球面法线决定，云带沿倾斜的纬线分布。只在改尺寸时计算纹理。
    struct GlobePixel { size_t index; Rgb color; float cover; };
    std::vector<GlobePixel> globeTexture;
    void prepareGlobe() {
        globeTexture.clear();
        const float radius=extent*.47f;
        for (int y=std::max(0,int(centerY-radius-1)); y<std::min(surface.height,int(centerY+radius+2)); ++y) {
            for (int x=std::max(0,int(centerX-radius-1)); x<std::min(surface.width,int(centerX+radius+2)); ++x) {
                const float nx=(x+.5f-centerX)/radius, ny=(y+.5f-centerY)/radius;
                const float rr=nx*nx+ny*ny;
                if(rr>=1) continue;
                const float nz=std::sqrt(1-rr), lat=.295f*nx+.857f*ny-.43f*nz;
                const float band=.5f+.5f*std::sin(26*lat+1.2f*std::sin(7*nx+4*nz));
                const float sun=std::max(0.f,-.66f*nx-.57f*ny+.38f*nz);
                const float limb=(1-nz)*(1-nz)*(.35f+.65f*sun), day=.13f+.87f*sun;
                globeTexture.push_back({size_t(y)*surface.width+x,
                    {int(10+day*(29+38*band)+65*limb),int(17+day*(52+42*band)+100*limb),
                     int(38+day*(79+41*band)+105*limb)},std::min(1.f,(1-rr)*radius*.55f)});
            }
        }
    }
    void drawGlobe(float reveal) {
        for(const auto& sample : globeTexture) {
            Pixel& p=surface.pixels[sample.index];
            const float a=reveal*sample.cover;
            p=pack({int(((p>>16)&255)*(1-a)+sample.color.r*a),
                    int(((p>>8)&255)*(1-a)+sample.color.g*a),int((p&255)*(1-a)+sample.color.b*a)});
        }
    }

    void drawParticles(float seconds) {
        constexpr bool isOrbit = CurrentTheme.type == Theme::Orbit;
        constexpr bool isHeart = CurrentTheme.type == Theme::Heart;
        const float phase=std::fmod(seconds,1.66f);
        const auto pulse=[phase](float peak,float width) {
            const float u=(phase-peak)/width;
            return std::exp(-u*u);
        };
        const float breathing=isHeart ? 1.f+.066f*pulse(.33f,.115f)+.038f*pulse(.62f,.14f) : 1.f;
        const float yaw = isOrbit ? seconds * .29f : .44f * std::sin(seconds * .7f);
        const float wind = .56f + .36f * std::sin(seconds * 2.7f);
        const float ca = std::cos(yaw), sa = std::sin(yaw);
        const float cr = std::cos(seconds * .50f), sr = std::sin(seconds * .50f);
        const float cf = std::cos(wind), sf = std::sin(wind);
        const float lean = .085f * std::sin(seconds * .78f);
        const float swim = seconds * 2.05f;
        const float glide = .068f * std::sin(seconds * .66f);
        const float bob = .085f * std::sin(seconds * .93f);
        const float pitch = .12f * std::cos(seconds * .93f);
        const float solid = std::clamp((seconds - .45f) / 1.80f, 0.0f, 1.0f);
        if constexpr (isOrbit) drawGlobe(solid);

        front.clear();
        for (const auto& particle : particles) {
            auto point = particle.point;
            if (particle.part == Part::Wing) {
                point.z += std::abs(point.x) * sf;
                point.x *= cf;
                point.x += lean * point.y;
            } else if constexpr (isHeart || isOrbit) {
                const float c = particle.part == Part::Ring ? cr : ca;
                const float s = particle.part == Part::Ring ? sr : sa;
                const float x = c * point.x + s * point.z;
                point.z = -s * point.x + c * point.z;
                point.x = x;
            }
            if constexpr (CurrentTheme.type == Theme::Whale) {
                // 鲸头附近只轻微起伏，越靠尾部摆动越明显。
                const float tail = std::clamp((point.x + .12f) / 1.22f, 0.0f, 1.0f);
                const float wiggle = std::sin(swim - point.x*2.4f);
                point.y = point.y * .95f + tail*tail*.31f*wiggle + pitch * point.x + bob;
                point.x = .84f * point.x + glide - .039f * tail*tail * wiggle*wiggle;
            }
            if constexpr (isOrbit) {
                const float y = .902f * point.y + .432f * point.z;
                point.z = -.432f * point.y + .902f * point.z;
                const float x = .956f * point.x + .293f * y;
                point.y = -.293f * point.x + .956f * y;
                point.x = x;
                // 只遮住球体后方的星环，前半圈从行星前方经过。
                if (particle.part == Part::Ring && point.z < 0 && point.x*point.x + point.y*point.y < .47f*.47f && solid > .84f) continue;
            }

            const float movement = 1.0f - std::clamp((seconds - particle.delay) / 1.84f, 0.0f, 1.0f);
            const float scatter = movement * movement * movement;
            const float x = centerX + point.x * breathing * extent;
            const float y = centerY + point.y * breathing * extent;
            const float twinkle = .74f + .26f * std::sin(seconds * 2.25f + particle.phase);
            float depth=std::clamp(.69f+point.z*.52f,.27f,.98f);
            if constexpr (isOrbit) {
                if (particle.part==Part::Shape) {
                    const float lit=std::clamp(.55f-point.x-point.y*.7f,.18f,1.f);
                    depth *= point.z<0 ? (1-.9f*solid) : lit;
                }
            }
            const float size = std::max(.85f, particle.size * pixelScale * (1.0f + .20f * point.z));
            const Projected output{x + (particle.fromX * surface.width - x) * scatter,
                                   y + (particle.fromY * surface.height - y) * scatter,
                                   point.z, size, twinkle * depth * (1.0f - .68f * scatter), particle.color};
            if (output.z < 0) paint(output);
            else front.push_back(output);
        }
        for (const auto& point : front) paint(point);
    }

    void paint(const Projected& point) {
        const Rgb tint = CurrentTheme.particle[point.color];
        if (point.color >= 2) surface.light(point.x, point.y, point.radius * 3.8f, tint, point.opacity * (point.color == 3 ? .23f : .12f));
        surface.light(point.x, point.y, point.radius, tint, point.opacity);
    }

    void text(const std::wstring& value, RECT area, HFONT font, Rgb color, UINT flags) const {
        const HGDIOBJ old = font ? SelectObject(surface.dc, font) : nullptr;
        SetTextColor(surface.dc, RGB(color.r, color.g, color.b));
        DrawTextW(surface.dc, value.c_str(), static_cast<int>(value.size()), &area, flags | DT_NOPREFIX);
        if (old) SelectObject(surface.dc, old);
    }

    // 短祝福超出一行时，在能容纳前后两句的中文标点处断行。
    std::wstring wrapGreeting(const std::wstring& message, LONG width) const {
        if (message.empty() || message.find_first_of(L"\r\n")!=std::wstring::npos) return message;
        const auto old=SelectObject(surface.dc,fonts[1]);
        const auto measure=[&](size_t start,size_t length) {
            SIZE size{};
            GetTextExtentPoint32W(surface.dc,message.data()+start,int(length),&size);
            return size.cx;
        };
        size_t cut=std::wstring::npos;
        if (measure(0,message.size())>width) {
            LONG best=width;
            for(size_t i=1; i<message.size(); ++i) {
                if(std::wstring_view(L"，。！？；、").find(message[i-1])==std::wstring_view::npos) continue;
                const LONG a=measure(0,i), b=measure(i,message.size()-i);
                if(a<=width && b<=width && std::abs(a-b)<best) {
                    best=std::abs(a-b);
                    cut=i;
                }
            }
        }
        SelectObject(surface.dc,old);
        if(cut==std::wstring::npos) return message;
        return message.substr(0,cut)+L"\n"+message.substr(cut);
    }

    void drawGreeting(const Greeting& greeting) const {
        const auto width = static_cast<LONG>(surface.width), height = static_cast<LONG>(surface.height);
        SetBkMode(surface.dc, TRANSPARENT);
        const LONG margin = static_cast<LONG>(27 * pixelScale);
        const LONG left = narrow ? margin : static_cast<LONG>(width * .574f);
        const LONG right = narrow ? width - margin : width - margin * 2;
        const LONG y = static_cast<LONG>(height * (narrow ? .635f : .359f));
        const LONG label = static_cast<LONG>(35 * pixelScale);
        const LONG titleHeight = static_cast<LONG>(std::max(42.0f, width * (narrow ? .112f : .081f)));
        text(L"送给 " + greeting.recipient, {left, y, right, y + label}, fonts[2], CurrentTheme.accent, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        text(CurrentTheme.title, {left, y + label, right, y + label + titleHeight}, fonts[0], CurrentTheme.ink, DT_CENTER | DT_SINGLELINE);
        text(wrapGreeting(greeting.message,right-left), {left, y + label + titleHeight, right, height - margin - 18}, fonts[1], CurrentTheme.ink, DT_CENTER | DT_WORDBREAK | DT_END_ELLIPSIS);
        text(L"空格 重播   ·   F2 改祝福", {margin, height - margin - 9, width - margin, height - 8}, fonts[2], CurrentTheme.accent, DT_RIGHT | DT_SINGLELINE);
        GdiFlush();
    }

    std::mt19937 random{90219u + CARD_THEME * 271u};
    std::vector<Particle> particles;
    std::vector<SkyLight> sky;
    std::vector<Projected> front;
    std::vector<Pixel> background;
    std::array<HFONT, 3> fonts{};
    bool narrow = false;
    float centerX = 0, centerY = 0, extent = 0, pixelScale = 1;
};
