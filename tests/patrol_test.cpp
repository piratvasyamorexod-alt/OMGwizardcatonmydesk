#include "patrol.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main(){
    using namespace wizard;
    for(auto bounds: {std::pair{0.0,1700.0},std::pair{-1000.0,-200.0},std::pair{10.0,15.0},std::pair{10.0,10.0}}){
        Patrol p;p.reset(bounds.first,bounds.second);
        int period=2*(p.walk_ticks()+turn_frames);
        bool seenRight=false,seenLeft=false,seenTurn=false;
        double previous=p.pose().x;
        for(int i=0;i<period*3;i++){
            Pose f=p.pose();
            assert(f.x>=bounds.first-1e-8&&f.x<=bounds.second+1e-8);
            assert(std::abs(f.x-previous)<=stride_pixels/walk_frames+1e-8);
            assert(f.frame>=0&&f.frame<(f.clip==Clip::turn?turn_frames:walk_frames));
            seenRight|=f.clip==Clip::right;seenLeft|=f.clip==Clip::left;seenTurn|=f.clip==Clip::turn;
            previous=f.x;p.advance();
        }
        assert(seenRight&&seenLeft&&seenTurn);
        assert(p.pose().clip==Clip::right&&p.pose().frame==0);
    }
    std::cout<<"Patrol state machine OK\n";
}
