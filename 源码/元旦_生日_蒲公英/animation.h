#pragma once
#include <string_view>

constexpr float Pi = 3.14159265f;
constexpr float Tau = 2 * Pi;
struct SkyLight { float x, y, size, phase, speed; int color; };
struct Speck { float x, y, size, phase; int color; };
class Scene {
public:
    Scene() {
        for (int i=0; i<120; ++i) sky.push_back({unit(),unit(),.6f+unit(),Tau*unit(),.6f+unit(),i%4});
        if constexpr (CARD_THEME == 1) buildCake();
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
        drawArtwork(seconds);
        drawGreeting(greeting);
        return true;
    }

    Surface surface;

private:
    float unit() { return std::generate_canonical<float, 24>(random); }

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
                const float light = halo * halo * .71f;
                const int grain = (static_cast<unsigned>(x) * 2579u + static_cast<unsigned>(y) * 1979u) % 13u > 8u;
                background[static_cast<std::size_t>(y) * width + x] = pack({base.r + static_cast<int>(haze.r * light) + grain,
                                                                          base.g + static_cast<int>(haze.g * light) + grain,
                                                                          base.b + static_cast<int>(haze.b * light) + grain});
            }
        }
        for (const auto font : fonts) if (font) DeleteObject(font);
        if constexpr (CARD_THEME==0) {
            // 滨水小楼的轮廓与窗灯缓存进背景，水中的倒影另行绘制。
            for(int block=0; block<39; ++block) {
                const float x0=-1.2f+block*.058f;
                const float h=.024f+.13f*std::pow(.5f+.5f*std::sin(block*7.13f),2.f);
                for(int y=std::max(0,int(centerY+(.74f-h)*extent)); y<std::min(height,int(centerY+.74f*extent)); ++y) {
                    for(int x=std::max(0,int(centerX+x0*extent)); x<std::min(width,int(centerX+(x0+.055f)*extent)); ++x) {
                        const int col=int((x-centerX-x0*extent)/pixelScale);
                        const int row=int((centerY+.74f*extent-y)/pixelScale);
                        const bool window=col>2 && col%5==0 && row%8<2 && (row/8+col+block)%4==0;
                        background[size_t(y)*width+x]=window ? pack({126,94,88}) : pack({17,16,34});
                    }
                }
            }
        }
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
    }


    void dot(float x,float y,float size,int color,float brightness) {
        const float radius=std::max(.74f,size*pixelScale);
        const auto ink=CurrentTheme.particle[color];
        surface.light(centerX+x*extent,centerY+y*extent,radius*3.4f,ink,brightness*.15f);
        surface.light(centerX+x*extent,centerY+y*extent,radius,ink,brightness);
    }

    // 线段由连续的微光点组成，可与烟火轨迹和种子的伞丝使用同一套画法。
    void stroke(float x,float y,float endX,float endY,int color,float brightness,float size=1.3f) {
        const float dx=endX-x,dy=endY-y;
        const int steps=std::max(1,static_cast<int>(std::hypot(dx,dy)*extent/(1.2f*pixelScale)));
        for(int i=0;i<=steps;++i) {
            const float t=static_cast<float>(i)/steps;
            dot(x+dx*t,y+dy*t,size,color,brightness);
        }
    }

    void fireworks(float seconds) {
        constexpr float positions[][3]={{-.42f,-.32f,.57f},{.27f,-.46f,.49f},{.26f,.18f,.46f},{-.40f,.13f,.39f}};
        for(int burst=0;burst<4;++burst) {
            const float time=std::fmod(seconds+burst*1.04f,4.1f);
            const float x=positions[burst][0], y=positions[burst][1], span=positions[burst][2];
            if(time<.76f) {
                const float p=time/.76f;
                const float h=(1-p)*(1-p);
                const float rocketY=y+(.91f-y)*h;
                for(int i=0;i<16;++i) dot(x,rocketY+i*.008f,2.6f-i*.08f,1,.90f-i*.046f);
                continue;
            }
            const float p=(time-.76f)/3.34f;
            // 爆点瞬亮，余烬受重力弯折。每段拖尾取自同一颗火星较早的位置。
            surface.light(centerX+x*extent,centerY+y*extent,.21f*extent,CurrentTheme.particle[burst],
                          .34f*std::exp(-13*p));
            const float fade=std::clamp((1-p)*1.38f,0.0f,1.0f);
            for(int ray=0;ray<100;++ray) {
                const float angle=ray*2.399963f+burst*.9f;
                const float layer=(ray%9==0 ? .47f : .79f+.21f*std::sin(ray*17.3f));
                const float radius=span*layer;
                const float dx=std::cos(angle)*radius,dy=std::sin(angle)*radius;
                for(int k=0;k<7;++k) {
                    const float age=std::max(0.f,p-k*.015f);
                    const float trail=1-std::exp(-4*age);
                    const float gravity=age*age*(.42f+.09f*std::sin(static_cast<float>(ray)));
                    const float wind=.055f*age*age;
                    const float ember=.78f+.22f*std::sin(ray+age*19);
                    dot(x+dx*trail+wind,y+dy*trail+gravity,k==0?2.5f:1.38f,
                        k==0&&ray%4==0?1:burst,fade*ember*(1-k*.13f));
                }
            }
        }
    }

    void waterLights(float t) {
        for(int strip=0; strip<4; ++strip) {
            const float phase=std::fmod(t+strip*1.04f,4.1f);
            const float glow=phase<.76f ? .07f : std::exp(-1.45f*(phase-.76f));
            const float x=strip==0 || strip==3 ? -.42f : .27f;
            for(int i=0; i<38; ++i) {
                const float d=i/38.f, wave=std::sin(i*17.3f+t*1.7f+strip);
                const float u=x+wave*(.013f+.10f*d);
                const float v=.755f+d*.14f;
                stroke(u,v,u+.009f+.034f*d,v,strip,glow*(1-d)*.58f,.9f);
            }
        }
    }

    void tier(float width,float y,float depth,float height,int count) {
        for(int i=0;i<count;++i) {
            const float angle=unit()*Pi, level=unit();
            const float x=width*std::cos(angle);
            const float edge=depth*std::sin(angle);
            const float drip=.15f+.12f*(.5f+.5f*std::cos(angle*17));
            const int color=level<drip?2:(level>.48f&&level<.57f?1:0);
            cake.push_back({x,y+edge+level*height,.8f+unit()*1.1f,unit()*Tau,color});
        }
        for(int i=0;i<count/3;++i) {
            const float angle=Tau*unit(),r=std::sqrt(unit());
            cake.push_back({width*r*std::cos(angle),y+depth*r*std::sin(angle),1+unit(),unit()*Tau,2});
        }
    }

    void pearlBorder(float width,float y,float depth,int count) {
        for(int bead=0; bead<count; ++bead) {
            const float angle=(bead+.5f)*Pi/count;
            const float x=width*std::cos(angle), by=y+depth*std::sin(angle);
            cake.push_back({x,by,2.8f,angle,2});
            if(bead+1==count) continue;
            for(int i=1; i<12; ++i) {
                const float u=i/12.f, a=(bead+.5f+u)*Pi/count;
                cake.push_back({width*std::cos(a), y+depth*std::sin(a)+.052f*std::sin(Pi*u),
                                1.45f,a,2});
            }
        }
    }

    void buildCake() {
        tier(.72f,.14f,.14f,.28f,1750);
        tier(.53f,-.085f,.116f,.25f,1350);
        pearlBorder(.72f,.22f,.14f,15);
        pearlBorder(.53f,-.023f,.116f,11);
        // 两圈椭圆镶边勾勒蛋糕托盘。
        for(int i=0; i<540; ++i) {
            const float a=i*Tau/540;
            cake.push_back({.81f*std::cos(a),.431f+.168f*std::sin(a),1.35f,a,3});
            cake.push_back({.82f*std::cos(a),.446f+.17f*std::sin(a),1.f,a,1});
        }
        for(int berry=0;berry<9;++berry) {
            const float angle=berry*Tau/9;
            const float cx=.47f*std::cos(angle), cy=-.118f+.08f*std::sin(angle);
            cake.push_back({cx-.011f,cy-.017f,4.f,angle,2});
            for(int i=0;i<42;++i) {
                const float a=Tau*unit(),r=.047f*std::sqrt(unit());
                cake.push_back({.47f*std::cos(angle)+r*std::cos(a),-.118f+.08f*std::sin(angle)+r*std::sin(a),1.6f,a,0});
            }
        }
    }

    void birthday(float t) {
        const float reveal=std::clamp(t/1.45f,0.0f,1.0f);
        for(const auto& p:cake) {
            const float lift=(1-reveal)*(1-reveal);
            dot(p.x+lift*.35f*std::sin(p.phase),p.y+lift*.69f,p.size,p.color,(.61f+.22f*std::sin(t*1.6f+p.phase))*reveal);
        }
        for(int i=0;i<3;++i) {
            const float x=(i-1)*.24f,top=i==1?-.54f:-.44f;
            stroke(x-.012f,-.12f,x-.012f,top,1,reveal,3);
            stroke(x+.008f,-.12f,x+.008f,top,2,reveal*.90f,2.8f);
            for(int band=0;band<4;++band) {
                const float y=top+.04f+band*.066f;
                stroke(x-.018f,y,x+.014f,y+.018f,0,reveal,1.55f);
            }
            const float flicker=.86f+.10f*std::sin(5*t+i)+.04f*std::sin(11*t-i);
            surface.light(centerX+x*extent,centerY+(top-.057f)*extent,.17f*extent,
                          {255,158,73},.24f*flicker*reveal);
            for(int flame=0;flame<38;++flame) {
                const float f=flame/38.0f;
                const float bend=.023f*f*f*std::sin(t*4.1f+i);
                const float flameY=top-.020f-f*(.097f+.013f*std::sin(5*t+i));
                dot(x+bend,flameY,4.6f*std::sin(Pi*f)+.95f,3,reveal*.87f);
                if(f<.65f) surface.light(centerX+(x+bend)*extent,centerY+flameY*extent,
                                          (1.3f+1.5f*std::sin(Pi*f/.65f))*pixelScale,{255,246,213},reveal*.8f);
            }
        }
    }

    void seed(float x,float y,float size,float angle,float opacity) {
        const float dx=std::cos(angle),dy=std::sin(angle);
        stroke(x,y,x+size*dx,y+size*dy,1,opacity*.76f,.94f);
        dot(x,y,1.45f,3,opacity);
        const float tipX=x+size*dx,tipY=y+size*dy;
        for(int rib=-3;rib<=3;++rib) {
            const float a=angle+rib*.41f;
            stroke(tipX,tipY,tipX+.43f*size*std::cos(a),tipY+.43f*size*std::sin(a),2,opacity,.94f);
        }
    }

    void dandelion(float t) {
        const float sway=.042f*std::sin(t*.88f);
        const float x=-.31f+sway,y=-.30f+.018f*std::cos(t*.88f);
        float oldX=-.50f,oldY=.82f;
        for(int i=1;i<=48;++i) {
            const float p=i/48.0f;
            const float nextX=-.50f+(x+.50f)*p+.065f*std::sin(p*Pi);
            const float nextY=.82f+(y-.82f)*p;
            stroke(oldX,oldY,nextX,nextY,0,.73f,2.1f);
            oldX=nextX;oldY=nextY;
        }
        // 齿状叶片以中脉为轴，叶尖也会被同一阵风轻轻抬起。
        for(int leaf=0; leaf<2; ++leaf) {
            const float dir=leaf==0 ? -1.f : 1.f;
            const float rootX=leaf==0 ? -.46f : -.42f, rootY=leaf==0 ? .70f : .54f;
            for(int i=1; i<=78; ++i) {
                const float u=i/78.f;
                const float midX=rootX+dir*.37f*u;
                const float midY=rootY-.19f*u-.12f*u*u+sway*u*.48f;
                const float lobes=.40f+.60f*std::pow(std::abs(std::sin(4*Pi*u)),.8f);
                const float half=.080f*std::sin(Pi*u)*lobes;
                stroke(midX-dir*half*.65f,midY-half,midX+dir*half*.65f,midY+half,0,.30f,.94f);
                dot(midX,midY,1.2f,1,.57f);
            }
        }
        for(int i=0;i<135;++i) {
            const float a=i*2.399963f;
            const float radius=.22f*std::sqrt((i+.5f)/135.0f);
            const float reach=.085f+radius*.62f+.029f*std::sin(a*3.1f);
            const float dx=std::cos(a),dy=std::sin(a);
            stroke(x,y,x+radius*dx,y+radius*dy,0,.28f,.84f);
            seed(x+radius*dx,y+radius*dy,reach,a,.58f+.28f*(i%7)/6);
        }
        for(int i=0;i<12;++i) {
            const float p=std::fmod(t*(.060f+.009f*(i%5))+i/12.0f,1.0f);
            const float a=i*2.399963f;
            const float xx=x+.20f+1.02f*p;
            const float yy=y-.22f*p+.125f*std::sin(p*5+a)+.22f*std::sin(a);
            seed(xx,yy,.052f+.027f*(i%3),-1.35f+.45f*std::sin(t*.92f+a),std::sin(p*Pi)*.90f);
        }
    }

    void drawArtwork(float t) {
        if constexpr (CARD_THEME==0) {
            waterLights(t);
            fireworks(t);
        }
        if constexpr (CARD_THEME==1) birthday(t);
        if constexpr (CARD_THEME==2) dandelion(t);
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

    std::vector<Speck> cake;
    std::vector<SkyLight> sky;
    std::mt19937 random{19547u + CARD_THEME};
    std::vector<Pixel> background;
    std::array<HFONT,3> fonts{};
    bool narrow=false;
    float centerX=0,centerY=0,extent=0,pixelScale=1;
};
