#include "ui/instruments.h"
#include "ui/workspace.h"
#include "ui/theme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace tpl::ui {
namespace {
constexpr ImU32 ink = IM_COL32(11,20,34,255), grid = IM_COL32(36,54,72,255);
constexpr ImU32 aqua = IM_COL32(80,232,210,255), label = IM_COL32(157,179,195,255);
void caption(ImDrawList* draw,float x,float y,const char* text,ImU32 color = label) {
    draw->AddText(fonts().mono,ImGui::GetFontSize()*0.72f,{x,y},color,text);
}
ImU32 heat(uint8_t intensity) {
    constexpr int colors[][3] = {{11,20,34},{28,40,71},{66,67,138},{45,153,177},{99,229,202},{253,219,128}};
    const float pos = intensity*5.0f/255;
    const int a = std::min(static_cast<int>(pos),4);
    const auto channel = [&](int n){return static_cast<int>(std::lerp(static_cast<float>(colors[a][n]),static_cast<float>(colors[a+1][n]),pos-a));};
    return IM_COL32(channel(0),channel(1),channel(2),255);
}
}
void signal_display(const app::Capture& c) {
    const float em = ImGui::GetFontSize();
    auto* d = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = std::max(10.0f,ImGui::GetContentRegionAvail().x);
    const float h = std::clamp(ImGui::GetContentRegionAvail().y-em*4.6f,em*11.0f,em*23.0f);
    ImGui::InvisibleButton("Signal history",{w,h});
    d->AddRectFilled(p,{p.x+w,p.y+h},ink,em*0.45f);
    if (w < 8*em) return;
    const float x = p.x+em*3.6f, right = p.x+w-em*0.9f, width=right-x;
    const float top=p.y+em*1.8f, wave_h=(h-em*4.9f)*0.62f, mid=top+wave_h/2;
    const float spec_top=top+wave_h+em*1.65f, bottom=p.y+h-em*1.3f;
    caption(d,p.x+em*0.8f,p.y+em*.45f,"WAVEFORM",aqua);
    float maximum=0.001f;
    for (auto point:c.scope) maximum=std::max({maximum,point.high,-point.low});
    const float gain=std::clamp(0.88f/maximum,1.0f,64.0f);
    char scale[40]; std::snprintf(scale,sizeof(scale),"DISPLAY  x%.1f",gain);
    caption(d,right-em*7.1f,p.y+em*.45f,scale);
    for(int i=0;i<=6;++i) {
        float xx=x+width*i/6;
        d->AddLine({xx,top},{xx,top+wave_h},grid);
        if (i%2==0) {
            const char* names[]={"-3 s","-2 s","-1 s","NOW"};
            caption(d,xx-(i==6 ? em*1.45f : 0),bottom+em*.12f,names[i/2]);
        }
    }
    for (int i=0;i<=4;++i) {
        const float yy=top+wave_h*i/4;
        d->AddLine({x,yy},{right,yy},i==2 ? IM_COL32(57,99,103,255):grid);
    }
    caption(d,p.x+em*.7f,mid-em*.42f,"0");
    char value[24]; std::snprintf(value,sizeof(value),"%.2f",1.0f/gain);
    caption(d,p.x+em*.7f,top,value);
    std::snprintf(value,sizeof(value),"-%.2f",1.0f/gain);
    caption(d,p.x+em*.7f,top+wave_h-em*.75f,value);
    const int bins=std::clamp(static_cast<int>(width/2.0f),1,static_cast<int>(c.scope.size()));
    const float step=width/bins;
    const float band_h=(bottom-spec_top)/app::Capture::bands;
    for(int i=0;i<bins;++i) {
        const size_t first=i*c.scope.size()/bins, last=(i+1)*c.scope.size()/bins;
        app::Envelope env{};
        std::array<uint8_t,app::Capture::bands> levels{};
        for(size_t j=first;j<last;++j) {
            const size_t k=(c.cursor+j)%c.scope.size();
            env.low=std::min(env.low,c.scope[k].low);
            env.high=std::max(env.high,c.scope[k].high);
            for(int b=0;b<app::Capture::bands;++b) levels[b]=std::max(levels[b],c.spectrum[k][b]);
        }
        const float xx=x+(i+.5f)*step;
        const float y1=mid-std::min(env.high*gain,1.0f)*wave_h*.48f;
        const float y2=mid-std::max(env.low*gain,-1.0f)*wave_h*.48f;
        d->AddLine({xx,y1-em*.11f},{xx,y2+em*.11f},IM_COL32(64,193,180,48),step+1);
        d->AddLine({xx,y1},{xx,std::max(y1+1,y2)},aqua,std::max(1.0f,step*.88f));
        for(int b=0;b<app::Capture::bands;++b) if(levels[b]) {
            const float yy=bottom-b*band_h;
            d->AddRectFilled({x+i*step,yy-band_h},{x+(i+1)*step+.3f,yy+.3f},heat(levels[b]));
        }
    }
    caption(d,p.x+em*.8f,top+wave_h+em*.38f,"SPECTROGRAM",IM_COL32(168,158,241,255));
    caption(d,p.x+em*.7f,spec_top,"24k");
    caption(d,p.x+em*.7f,bottom-em*.8f,"94Hz");
    d->AddRect(p,{p.x+w,p.y+h},grid,em*.45f);
}
void satellite_display(const app::Navigation& n) {
    const float em=ImGui::GetFontSize();
    const auto at=ImGui::GetCursorScreenPos();
    const float w=ImGui::GetContentRegionAvail().x, h=em*7.2f;
    auto* d=ImGui::GetWindowDrawList();
    ImGui::Dummy({w,h});
    d->AddRectFilled(at,{at.x+w,at.y+h},ink,em*.45f);
    const float r=std::min(h*.36f,w*.21f);
    const ImVec2 center{at.x+r+em*.8f,at.y+h*.52f};
    for (int i=1;i<=3;++i) d->AddCircle(center,r*i/3,grid,60);
    d->AddLine({center.x-r,center.y},{center.x+r,center.y},grid);
    d->AddLine({center.x,center.y-r},{center.x,center.y+r},grid);
    caption(d,center.x-em*.22f,at.y+em*.05f,"N");
    for(const auto& sat:n.sky) {
        const float angle=sat.azimuth*std::numbers::pi_v<float>/180.0f;
        const float radius=r*(1.0f-std::clamp(sat.elevation/90.0f,0.0f,1.0f));
        d->AddCircleFilled({center.x+radius*std::sin(angle),center.y-radius*std::cos(angle)},em*.19f,sat.signal>0?aqua:label);
    }
    const float left=center.x+r+em*.9f;
    if (left+em*4.5f<at.x+w) {
        caption(d,left,at.y+em*1.15f,"IN VIEW");
        char count[16]; std::snprintf(count,sizeof(count),"%02d",n.in_view);
        d->AddText(fonts().mono,em*1.8f,{left,at.y+em*2.15f},aqua,count);
        std::snprintf(count,sizeof(count),"%d used",n.used);
        caption(d,left,at.y+em*4.7f,count);
    }
}
}

