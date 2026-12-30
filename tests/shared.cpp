#include "../SharedWatch.h"
#include <iostream>
#include <algorithm>
#include <stdexcept>
using Watch=rsc::SharedWatch;
static int checks=0;
void verify(bool ok,const char* msg){
 if(!ok)throw std::runtime_error(msg);
 ++checks;
}
void test(int local,int remote){
 Watch w;
 Watch::Paths p{{remote,1,1800,false},{remote,2,3500,false}};
 w.accepted(0,51,true,true);w.accepted(1,51,true,true);
 w.afterStations(true);
 verify(w.useProbe(false,true),"peer: check live");
 verify(!w.useProbe(false,true),"no consecutive probes");
 verify(w.changed(51,p)==std::array<bool,2>{false,false},"stable catalogue");
 verify(w.fallback(0,false)==1500 && w.fallback(1,true)==1500,"busy: background check");
 std::reverse(p.begin(),p.end());
 verify(w.changed(51,p)==std::array<bool,2>{false,false},"context order ignored");
 verify(w.changed(52,p)==std::array<bool,2>{true,true},"peer revision, both bands");
 w.accepted(0,52,false,false);
 verify(w.changed(52,p)==std::array<bool,2>{false,true},"R2 did not consume R1's new revision");
 w.accepted(1,52,true,true);
 verify(w.changed(52,p)==std::array<bool,2>{false,false},"no continuous refresh");
 verify(w.fallback(1,false)==1500 && w.fallback(0,false)==3000,"different interlocks");
 verify(w.changed(53,p)==std::array<bool,2>{true,true},"busy again");
 w.accepted(0,53,true,true);w.accepted(1,54,false,false);
 verify(w.changed(54,p)==std::array<bool,2>{true,false},"change between two GETs");
 verify(w.changed(1,p)==std::array<bool,2>{true,true},"restart or wrap");
 verify(w.changed(54,{{remote,1,1800,true},{remote,2,3500,false}})[1],"remote PTT");
 verify(w.changed(54,{{remote,1,3500,true},{remote,2,1800,false}})[0],"remote LF");
 verify(w.changed(54,{})[0],"peer left");
 w.afterStations(true);verify(!w.useProbe(true,true),"pending write");
 w.afterStations(true);verify(!w.useProbe(false,false),"stale or different LF");
 w={};w.afterStations(false);verify(!w.useProbe(false,true),"no extra timer for single client");
 w.afterStations(true);w.accepted(0,-1,false,false);
 verify(w.fallback(0,false)==1500,"legacy revision");
 w={};verify(w.fallback(1,false)==4000,"single client monitor");
 std::cout<<"OK STN "<<remote<<" -> STN "<<local<<" 160/80: revisions, ownership, PTT, LF, fallback, restart."<<std::endl;
}
int main(){
 try{test(3,1);test(1,3);std::cout<<"SHARED WATCH PASS "<<checks<<" checks; no I/O to RSC.\n";}
 catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
