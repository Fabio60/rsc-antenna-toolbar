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
 // Saved format and native registrations both use physical modifiers.
 static Qt::KeyboardModifier physicalCtrl(){
#ifdef Q_OS_MAC
  return Qt::MetaModifier; // in Qt's default mapping, Qt Control means Command
#else
  return Qt::ControlModifier;
#endif
 }
 static Qt::KeyboardModifier modifierKey(int key){
  switch(key){
   case Qt::Key_Shift:return Qt::ShiftModifier;
   case Qt::Key_Control:return Qt::ControlModifier;
   case Qt::Key_Meta:return Qt::MetaModifier;
   case Qt::Key_Alt:return Qt::AltModifier;
   default:return Qt::NoModifier;
  }
 }
 static int bits(Qt::KeyboardModifiers m){
  if(m.testFlag(Qt::GroupSwitchModifier))return -1;
  int b=(m.testFlag(Qt::AltModifier)?1:0)|(m.testFlag(physicalCtrl())?2:0)|
        (m.testFlag(Qt::ShiftModifier)?4:0);
#ifdef Q_OS_MAC
  if(m.testFlag(Qt::ControlModifier))b|=8;
#else
  if(m.testFlag(Qt::MetaModifier))return -1;
#endif
  return b;
 }
 static QString prefix(int b){
  if(b<0)return {};
  QString s;
  if(b&2)s+="Ctrl+";
  if(b&1)s+="Alt+";
  if(b&4)s+="Shift+";
  if(b&8)s+="Cmd+";
  return s;
 }
 // A shifted 1 can arrive as Key_Exclam. Store the key code, not the
 // translated character, and name it after the main-row digit.
 static int baseKey(int key,quint32 native,Qt::KeyboardModifiers m){
  if(!m.testFlag(Qt::KeypadModifier) && m.testFlag(Qt::ShiftModifier) &&
     !(key>=Qt::Key_A&&key<=Qt::Key_Z) && !(key>=Qt::Key_F1&&key<=Qt::Key_F24)){
#ifdef Q_OS_MAC
   // macOS virtual keycodes for the number row on IT/US keyboards.
   switch(native){
    case 0x1d:return Qt::Key_0; case 0x12:return Qt::Key_1;
    case 0x13:return Qt::Key_2; case 0x14:return Qt::Key_3;
    case 0x15:return Qt::Key_4; case 0x17:return Qt::Key_5;
    case 0x16:return Qt::Key_6; case 0x1a:return Qt::Key_7;
    case 0x1c:return Qt::Key_8; case 0x19:return Qt::Key_9;
   }
#else
   if(native>=0x30 && native<=0x39)return int(native); // Windows VK_0..VK_9
#endif
  }
  return key;
 }
 static RouteChord capture(const QKeyEvent &e,Qt::KeyboardModifiers picked=Qt::NoModifier){
  if(e.type()!=QEvent::KeyPress || e.isAutoRepeat() || modifierKey(e.key())!=Qt::NoModifier)return {};
  const auto native=e.nativeVirtualKey();
  if(native>255)return {};
  const auto m=e.modifiers()|(picked&(physicalCtrl()|Qt::ShiftModifier));
  const int mods=bits(m);
  if(mods<0)return {};
  const int k=baseKey(e.key(),native,m);
  const bool pad=m.testFlag(Qt::KeypadModifier);
  const bool functionKey=k>=Qt::Key_F1 && k<=Qt::Key_F24;
  const bool digit=k>=Qt::Key_0 && k<=Qt::Key_9;
  const bool letter=k>=Qt::Key_A && k<=Qt::Key_Z;
  const bool padOp=pad&&(k==Qt::Key_Plus||k==Qt::Key_Minus||k==Qt::Key_Asterisk||
                         k==Qt::Key_Slash||k==Qt::Key_Period||k==Qt::Key_Comma);
  if(!functionKey&&!digit&&!letter&&!padOp)return {};
  if(!functionKey && !pad && !mods)return {};
  const auto base=QKeySequence(QKeyCombination(Qt::NoModifier,Qt::Key(k))).toString(QKeySequence::NativeText);
  if(base.isEmpty())return {};
  return {int(native),mods,prefix(mods)+(pad?QStringLiteral("Num "):QString())+base};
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
