#include "gpu.hpp"
#include <cstdio>
using namespace live;

int wmain(){
    try{
        winrt::init_apartment();
        AtExit done{[]{winrt::uninit_apartment();}};
        auto screen=MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);
        const auto list=adaptersFor(screen);
        need(!list.empty(),L"无可用显卡");
        Device automatic;automatic.init(screen);
        int index=0;
        for(auto& card:list){
            Device selected;selected.init(screen,card.id);
            printf("GPU %d %s connected %d selected %d automatic %d\n",++index,
                winrt::to_string(card.label).c_str(),card.drivesMonitor,
                selected.adapterId==card.id,automatic.adapterId==card.id);
            need(card.id && !selected.fallback && selected.adapterId==card.id,L"手动选择失败");
            if(card.drivesMonitor)need(automatic.adapterId==card.id,L"自动选择失败");
        }
        Device missing;missing.init(screen,UINT64_MAX);
        need(missing.adapterId==automatic.adapterId && missing.fallback,L"显卡回退失败");
        puts("PASS hardware selection, monitor default, missing adapter");
        return 0;
    }catch(...){printf("FAIL %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
