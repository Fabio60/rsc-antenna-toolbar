#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <tuple>
#include <vector>

// Scheduling only. This class has no network access and CANNOT enable a route.
// A revision change invalidates both panels, including the one with unchanged
// local RX/TX IDs. Availability always comes from a new effective context.
namespace rsc {
struct SharedWatch {
 using Time=std::int64_t;
 using Paths=std::vector<std::tuple<int,int,int,bool>>;
 struct Mark {
  Time revision=-1;
  bool blocked=false;
  bool remoteBusy=false;
  bool operator==(const Mark&) const = default;
 };
 std::array<Mark,2> view{};
 bool peerOnline=false;
 bool probeNext=false;
 Paths remote;
 bool remoteKnown=false;
 bool useProbe(bool pending,bool eligible) {
  const bool due=probeNext && !pending && eligible;
  probeNext=false;
  return due;
 }
 void afterStations(bool otherOnline) {
  peerOnline=otherOnline;
  probeNext=otherOnline || view[0].remoteBusy || view[1].remoteBusy;
 }
 void accepted(int r,Time revision,bool blocked,bool foreignOwner) {
  view.at(r)={revision,blocked,foreignOwner};
 }
 int fallback(int r,bool armed)const {
  const auto &v=view.at(r);
  if(v.remoteBusy || (v.blocked && peerOnline))return 1500;
  if(peerOnline && v.revision<0)return 1500;
  if(peerOnline && !armed)return 3000;
  return armed?1500:4000;
 }
 // Revision belongs to each rendered grid, not the last reply in the cycle.
 // A PTT or LF change on another station can change interlocks at stable revision.
 std::array<bool,2> changed(Time revision,Paths peers) {
  std::sort(peers.begin(),peers.end());
  const bool remoteMoved=remoteKnown && remote!=peers;
  remote.swap(peers);remoteKnown=true;
  std::array<bool,2> refresh{};
  for(int r=0;r<2;r++)
   refresh[r]=remoteMoved || (revision>=0 && view[r].revision>=0 && revision!=view[r].revision);
  return refresh;
 }
};
}
