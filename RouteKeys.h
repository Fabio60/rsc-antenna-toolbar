#pragma once
#include <QtCore>
#include <QtGui>
#include <tuple>
#include <functional>
#include <memory>

// Persist an address in the *displayed* grids, not a radio path or a widget.
// In particular an RX-only route still counts as a position in the RX row.
struct RouteSlot {
 int radio=0,row=0,column=0; // zero based, row 0 TX / row 1 RX
 bool operator==(const RouteSlot &b)const=default;
 bool operator<(const RouteSlot &b)const{
  return std::tie(radio,row,column)<std::tie(b.radio,b.row,b.column);
 }
 bool valid()const{return radio>=0 && radio<2 && row>=0 && row<2 && column>=0 && column<1024;}
 QString label()const{return QString("R%1 / %2 / #%3").arg(radio+1).arg(row?"RX":"TX").arg(column+1);}
};

struct RouteChord {
 int vk=-1;
 int modifiers=0; // Low four bits: Alt, physical Ctrl, Shift, Command.
 QString display;
 bool valid()const{
  if(modifiers<0 || modifiers>15 || display.isEmpty() || display.size()>64)return false;
#ifdef Q_OS_WIN
  return vk>0 && vk<255 && !(modifiers&8);
#else
  return vk>=0 && vk<=127; // 0 is the physical A key on a Mac.
#endif
 }
 bool sameKey(const RouteChord &b)const{return vk==b.vk && modifiers==b.modifiers;}
 static RouteChord capture(const QKeyEvent &e){
  const int k=e.key();
  auto m=e.modifiers();
  const bool pad=m.testFlag(Qt::KeypadModifier);
  const bool functionKey=k>=Qt::Key_F1 && k<=Qt::Key_F24;
  const bool digit=k>=Qt::Key_0 && k<=Qt::Key_9;
  const bool letter=k>=Qt::Key_A && k<=Qt::Key_Z;
  const bool padOp=pad&&(k==Qt::Key_Plus||k==Qt::Key_Minus||k==Qt::Key_Asterisk||
                         k==Qt::Key_Slash||k==Qt::Key_Period||k==Qt::Key_Comma);
  if(!functionKey&&!digit&&!letter&&!padOp)return {};
  if(m.testFlag(Qt::GroupSwitchModifier))return {};
  int mods=(m.testFlag(Qt::AltModifier)?1:0)|(m.testFlag(Qt::ShiftModifier)?4:0);
#ifdef Q_OS_MAC
  // Qt's default mapping on macOS: Control is Command and Meta is Control.
  mods|=(m.testFlag(Qt::MetaModifier)?2:0)|(m.testFlag(Qt::ControlModifier)?8:0);
#else
  if(m.testFlag(Qt::MetaModifier))return {};
  mods|=m.testFlag(Qt::ControlModifier)?2:0;
#endif
  // Leave ordinary typing and frequency entry alone. Single F and numeric
  // keypad keys are allowed; alphanumerics on the main keyboard need a chord.
  if(!functionKey && !pad && !(mods&11))return {};
  const auto native=e.nativeVirtualKey();
  if(native>255)return {};
  auto label=QKeySequence(e.keyCombination()).toString(QKeySequence::NativeText);
  if(pad && !label.contains("Num",Qt::CaseInsensitive))label.prepend("Num ");
  return {int(native),mods,label};
 }
};
using AntennaKeyMap=QMap<RouteSlot,RouteChord>;

inline QString duplicateKey(const AntennaKeyMap &map,const RouteSlot &position,const RouteChord &key){
 for(auto it=map.cbegin();it!=map.cend();++it)
  if(it.key()!=position && it.value().sameKey(key))return it.key().label();
 return {};
}
// Keep v1 read-only: only STN 3 (the verified 0.4.9 setup) inherits it.
// Saving an empty array in v2 is intentional: clearing a profile is durable.
inline QString stationKeysPath(int sid){
 return QStringLiteral("routeKeys/v2/STN%1").arg(sid);
}
inline void saveRouteKeys(QSettings &s,int sid,const AntennaKeyMap &map){
 if(sid<1||sid>16)return;
 QJsonArray rows;
 for(auto i=map.cbegin();i!=map.cend();++i){
  auto p=i.key();auto k=i.value();
  rows.append(QJsonArray{p.radio,p.row,p.column,k.vk,k.modifiers,k.display});
 }
 s.setValue(stationKeysPath(sid),QJsonDocument(rows).toJson(QJsonDocument::Compact));
 s.sync();
}
inline AntennaKeyMap loadRouteKeys(QSettings &s,int sid){
 AntennaKeyMap result;
 if(sid<1||sid>16)return result;
 s.sync(); // the other station may have been edited in another process
 auto path=stationKeysPath(sid);
 if(sid==3 && !s.contains(path))path=QStringLiteral("routeKeys/v1");
 for(auto v:QJsonDocument::fromJson(s.value(path).toByteArray()).array()){
  auto a=v.toArray();
  if(a.size()!=6)continue;
  RouteSlot p{a.at(0).toInt(-1),a.at(1).toInt(-1),a.at(2).toInt(-1)};
  RouteChord k{a.at(3).toInt(-1),a.at(4).toInt(-1),a.at(5).toString()};
  if(p.valid() && k.valid() && duplicateKey(result,p,k).isEmpty())result.insert(p,k);
 }
 return result;
}

// Only the explicitly assigned combinations are registered with the OS.
// No keyboard hook, polling of keyboard state, or synthetic keyboard input.
class NativeRouteKeys final {
 struct Impl;
 std::unique_ptr<Impl> d;
public:
 explicit NativeRouteKeys(std::function<void(RouteSlot)> press);
 ~NativeRouteKeys();
 void clear();
 QString bind(const AntennaKeyMap &bindings,bool includeSecond=true);
};
