#include "patrol.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main(){
    using namespace wizard;
    static_assert(walk_frames==36 && fps==30);
    assert(std::abs(stride_pixels-52.0*224.0/440.0)<1e-8);
    for(auto bounds: {std::pair{0.0,1700.0},std::pair{-1000.0,-200.0},std::pair{10.0,15.0},std::pair{10.0,10.0}}){
        Patrol p;p.reset(bounds.first,bounds.second);
        int period=2*p.walk_ticks();
        double previous=p.pose().x;
        for(int i=0;i<period*3;i++){
            Pose f=p.pose();
            int half=(i%period)/p.walk_ticks(), phase=i%p.walk_ticks();
            assert(f.clip==(half==0?Clip::right:Clip::left));
            assert(f.frame==phase%walk_frames);
            assert(f.x>=bounds.first-1e-8&&f.x<=bounds.second+1e-8);
            assert(std::abs(f.x-previous)<=stride_pixels/walk_frames+1e-8);
            if(i>0 && phase!=0) assert(half==0 ? f.x>=previous-1e-8 : f.x<=previous+1e-8);
            if(phase==0) assert(std::abs(f.x-(half==0?p.left_boundary():p.right_boundary()))<1e-8);
            previous=f.x;p.advance();
        }
        assert(p.pose().clip==Clip::right&&p.pose().frame==0);
    }
    std::cout<<"InkCat 2D patrol OK\n";
}
