#include "RouteKeys.h"
#include <vector>
#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_MAC)
#include <Carbon/Carbon.h>
#endif

struct NativeRouteKeys::Impl
#ifdef Q_OS_WIN
 : QAbstractNativeEventFilter
#endif
{
 std::function<void(RouteSlot)> press;
 QHash<int,RouteSlot> routes;
 // Each active shortcut has a per-user lease. Do not rely on every OS
 // rejecting duplicate registrations by two processes in the same way.
 std::vector<std::unique_ptr<QLockFile>> leases;
 bool reserve(const RouteChord &key){
  const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
  if(dir.isEmpty()||!QDir().mkpath(dir))return false;
  const auto file=QStringLiteral("/antenna-key-%1-%2.lock").arg(key.vk).arg(key.modifiers);
  auto lease=std::make_unique<QLockFile>(dir+file);
  lease->setStaleLockTime(0); // A contest can run much longer than 30 s.
  if(!lease->tryLock(0))return false;
  leases.push_back(std::move(lease));
  return true;
 }
 // Don't reuse an id on reconfiguration: queued events must not select a
 // different position after editing a key or changing stations.
 int serial=0x200;
#ifdef Q_OS_WIN
 bool nativeEventFilter(const QByteArray &,void *message,qintptr *result) override {
  const auto *msg=static_cast<const MSG *>(message);
  if(!msg || msg->hwnd || msg->message!=WM_HOTKEY)return false;
  const auto it=routes.constFind(int(msg->wParam));
  if(it==routes.cend())return false;
  const auto address=it.value();
  if(result)*result=0;
  if(DWORD(GetTickCount()-msg->time)<400)press(address);
  return true;
 }
#elif defined(Q_OS_MAC)
 static constexpr OSType signature=0x5253434b; // RSCK
 EventHandlerRef handler=nullptr;
 QMap<int,EventHotKeyRef> refs;
 QSet<int> held;
 static OSStatus onKey(EventHandlerCallRef,EventRef e,void *user){
  EventHotKeyID token{};
  if(GetEventParameter(e,kEventParamDirectObject,typeEventHotKeyID,nullptr,
                       sizeof(token),nullptr,&token)!=noErr || token.signature!=signature)
   return eventNotHandledErr;
  auto *self=static_cast<Impl*>(user);
  const int id=int(token.id);
  if(GetEventKind(e)==kEventHotKeyReleased){
   self->held.remove(id);
   return noErr;
  }
  if(!self->routes.contains(id)||self->held.contains(id))return noErr;
  self->held.insert(id);
  if(GetCurrentEventTime()-GetEventTime(e)<0.4)self->press(self->routes.value(id));
  return noErr;
 }
#endif
 explicit Impl(std::function<void(RouteSlot)> action):press(std::move(action)){
#ifdef Q_OS_WIN
  QCoreApplication::instance()->installNativeEventFilter(this);
#elif defined(Q_OS_MAC)
  const EventTypeSpec events[]={{kEventClassKeyboard,kEventHotKeyPressed},
                                {kEventClassKeyboard,kEventHotKeyReleased}};
  if(InstallEventHandler(GetApplicationEventTarget(),&onKey,2,events,this,&handler)!=noErr)
   handler=nullptr;
#endif
 }
 void clear(){
#ifdef Q_OS_WIN
  for(auto id:routes.keys())UnregisterHotKey(nullptr,id);
#elif defined(Q_OS_MAC)
  for(auto ref:refs)UnregisterEventHotKey(ref);
  refs.clear();
  held.clear();
#endif
  routes.clear();
  leases.clear();
 }
 ~Impl(){
  clear();
#ifdef Q_OS_WIN
  if(auto *app=QCoreApplication::instance())app->removeNativeEventFilter(this);
#elif defined(Q_OS_MAC)
  if(handler)RemoveEventHandler(handler);
#endif
 }
 bool add(int id,const RouteChord &k){
#ifdef Q_OS_WIN
  const auto flags=UINT(MOD_NOREPEAT)|(k.modifiers&1?MOD_ALT:0)|
        (k.modifiers&2?MOD_CONTROL:0)|(k.modifiers&4?MOD_SHIFT:0);
  return RegisterHotKey(nullptr,id,flags,UINT(k.vk))!=FALSE;
#elif defined(Q_OS_MAC)
  if(!handler)return false;
  const UInt32 flags=(k.modifiers&1?optionKey:0)|(k.modifiers&2?controlKey:0)|
       (k.modifiers&4?shiftKey:0)|(k.modifiers&8?cmdKey:0);
  EventHotKeyRef ref=nullptr;
  EventHotKeyID token{signature,UInt32(id)};
  if(RegisterEventHotKey(UInt32(k.vk),flags,token,GetApplicationEventTarget(),0,&ref)!=noErr)
   return false;
  refs.insert(id,ref);
  return true;
#else
  Q_UNUSED(id);Q_UNUSED(k);return false;
#endif
 }
};

NativeRouteKeys::NativeRouteKeys(std::function<void(RouteSlot)> f):d(std::make_unique<Impl>(std::move(f))){}
NativeRouteKeys::~NativeRouteKeys()=default;
void NativeRouteKeys::clear(){d->clear();}
QString NativeRouteKeys::bind(const AntennaKeyMap &map,bool includeSecond){
 clear();
 for(auto it=map.cbegin();it!=map.cend();++it){
  const auto pos=it.key();const auto &key=it.value();
  if(!includeSecond && pos.radio==1)continue;
  const int id=++d->serial;
  if(!pos.valid()||!key.valid()||id>0xbfff||!d->reserve(key)||!d->add(id,key)){
   clear();
   return QString("%1 · %2\nBusy or reserved. Use a different key in each active Toolbar.")
          .arg(pos.label(),key.display);
  }
  d->routes.insert(id,pos);
 }
 return {};
}
