#include "SharedWatch.h"
#include <cmath>
#include <QtWidgets>
#include <array>
#include <functional>
#include <QtNetwork>
#ifdef Q_OS_MAC
#include <ApplicationServices/ApplicationServices.h>
#endif
// Dock reads public window metadata only and moves our own toolbar.
struct DockWindow {
 QString owner;
 qint64 id;
 QRect rect;
};
#ifdef Q_OS_WIN
#include "WinDock.inc"
#endif
static QList<DockWindow> visibleWindows(){
 QList<DockWindow> result;
#ifdef Q_OS_MAC
 auto list=CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly|kCGWindowListExcludeDesktopElements,kCGNullWindowID);
 if(!list) return result;
 for(CFIndex i=0;i<CFArrayGetCount(list);++i){
  auto d=(CFDictionaryRef)CFArrayGetValueAtIndex(list,i);
  int layer=-1;
  auto l=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowLayer);
  if(!l || !CFNumberGetValue(l,kCFNumberIntType,&layer) || layer!=0) continue;
  qint64 id=0,pid=0;
  auto number=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowNumber);
  auto process=(CFNumberRef)CFDictionaryGetValue(d,kCGWindowOwnerPID);
  if(!number || !CFNumberGetValue(number,kCFNumberSInt64Type,&id) || id<=0) continue;
  if(!process || !CFNumberGetValue(process,kCFNumberSInt64Type,&pid) || pid==QCoreApplication::applicationPid()) continue;
  CGRect b{};
  auto bounds=(CFDictionaryRef)CFDictionaryGetValue(d,kCGWindowBounds);
  if(!bounds || !CGRectMakeWithDictionaryRepresentation(bounds,&b)) continue;
  QRect q(qRound(b.origin.x),qRound(b.origin.y),qRound(b.size.width),qRound(b.size.height));
  if(q.width()<320 || q.height()<150) continue;
  auto name=(CFStringRef)CFDictionaryGetValue(d,kCGWindowOwnerName);
  result.append(DockWindow{name ? QString::fromCFString(name) : QString("PID %1").arg(pid),id,q});
 }
 CFRelease(list);
#elif defined(Q_OS_WIN)
 EnumWindows(toolbarEnumWindow,reinterpret_cast<LPARAM>(&result));
#endif
 return result;
}
static QRect dockWindow(const QList<DockWindow> &windows,qint64 selected){
 QRect best;
 for(const auto &w:windows){
  if(selected){
   if(w.id==selected) return w.rect;
   continue;
  }
  auto key=w.owner.toLower();
  key.replace(QChar(0x00e6),QStringLiteral("ae"));
  key.remove(QRegularExpression("[^a-z0-9]"));
  if(!key.startsWith("aethersdr")) continue;
  const auto &q=w.rect;
  if(qint64(q.width())*q.height()>qint64(best.width())*best.height()) best=q;
 }
 return best;
}
static QRect dockPosition(QRect q,QRect area,int minWidth,int h){
 const int w=qMax(minWidth,qMin(q.width(),area.width()));
 const int x=qBound(area.left(),q.x(),qMax(area.left(),area.right()+1-w));
 int y=q.bottom()+2;
 if(y+h>area.bottom()+1) y=q.bottom()-h+1;
 y=qBound(area.top(),y,qMax(area.top(),area.bottom()+1-h));
 return QRect(x,y,w,h);
}
// Antenna captions must not impose a minimum width on the whole window.
class RouteButton final : public QPushButton {
 // A network lock is not an antenna availability change. Draw the confirmed
 // route while input is inhibited; only the requested button gets a rim.
 bool waiting=false, refreshing=false, stale=false, available=true, managed=false;
 QVariantAnimation fade;
 qreal level=0;
 static QColor blend(const QColor &a,const QColor &b,qreal t){
  return QColor::fromRgbF(a.redF()+(b.redF()-a.redF())*t,
                          a.greenF()+(b.greenF()-a.greenF())*t,
                          a.blueF()+(b.blueF()-a.blueF())*t);
 }
public:
 int antennaId=-1;
 void setWaiting(bool on){if(waiting!=on){waiting=on;update();}}
 void setReading(bool on,bool last){
  if(refreshing==on && stale==last)return;
  refreshing=on;stale=last;update();
 }
 void applyRoute(int id,bool usable,bool allow,bool selected,bool animate){
  managed=true;
  antennaId=id;
  available=usable;
  setEnabled(allow&&usable);
  if(!animate || isChecked()!=selected){
   fade.stop();
   setChecked(selected);
   const qreal target=selected?1.0:0.0;
   if(animate && isVisible() && level!=target){
    fade.setStartValue(level);
    fade.setEndValue(target);
    fade.start();
   }else level=target;
  }
  update();
 }
 explicit RouteButton(const QString &name):QPushButton(name){
  setAutoDefault(false);
  setObjectName("route");
  setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
  setMinimumWidth(0);
  setAccessibleName(name);
  fade.setDuration(95);
  fade.setEasingCurve(QEasingCurve::OutCubic);
  connect(&fade,&QVariantAnimation::valueChanged,this,[this](const QVariant &v){
   level=v.toReal();
   update();
  });
 }
 QSize minimumSizeHint() const override {return QSize(0,QPushButton::sizeHint().height());}
 QSize sizeHint() const override {return QSize(72,QPushButton::sizeHint().height());}
protected:
 // Demo uses the normal exclusive group. Live state comes only from the GET.
 void nextCheckState() override {
  if(!managed)QPushButton::nextCheckState();
 }
 void paintEvent(QPaintEvent *) override {
  const bool enabled=isEnabled();
  const bool dim=!enabled && !(refreshing&&available);
  const bool hover=enabled && underMouse();
  const qreal t=managed?level:(isChecked()?1.0:0.0);
  QColor base=dim?QColor("#162535"):hover?QColor("#29445a"):QColor("#1c3043");
  QColor fill=blend(base,stale?QColor("#324254"):QColor("#0878aa"),t);
  QColor edge=blend(hover?QColor("#58809b"):QColor("#365069"),
                    stale?QColor("#64798a"):QColor("#45c9ee"),t);
  if(enabled && isDown())fill=fill.darker(114);
  if(waiting)edge=QColor("#ffc96b");
  else if(hasFocus()&&enabled&&window()->testAttribute(Qt::WA_KeyboardFocusChange))edge=edge.lighter(135);
  const QColor ink=stale&&isChecked()?QColor("#bdcbd8"):
                   dim&&!isChecked()?QColor("#728399"):t>0.5?QColor("#ffffff"):QColor("#dce8f2");
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  QLinearGradient bg(0,0,0,height());
  bg.setColorAt(0,fill.lighter(110));
  bg.setColorAt(1,fill.darker(106));
  p.setBrush(bg);
  p.setPen(QPen(edge,1));
  p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),2.5,2.5);
  p.setPen(ink);
  const int room=qMax(0,width()-6);
  // A disabled control can be a free antenna in MONITOR. Only a
  // confirmed controller restriction gets the cross, in either mode.
  const QString mark=managed && !available && !stale?QStringLiteral("× "):QString();
  QString caption=text();
  // Prefer "BVG NW" to four indistinguishable "80m BVG…" captions.
  if(fontMetrics().horizontalAdvance(mark+caption)>room){
   static const QRegularExpression bandPrefix(R"(^[0-9]+(?:[.,][0-9]+)?[mM]\s+)");
   const auto match=bandPrefix.match(caption);
   if(match.hasMatch())caption.remove(0,match.capturedLength());
   caption=fontMetrics().elidedText(caption,Qt::ElideMiddle,qMax(0,room-fontMetrics().horizontalAdvance(mark)));
  }
  caption.prepend(mark);
  p.drawText(rect(),Qt::AlignCenter|Qt::TextSingleLine,caption);
 }
};
class Toolbar : public QWidget {
#ifdef RSC_OFFLINE_PANE_TEST
 friend int checkPanels();
#endif
 std::array<QWidget*,2> panels{};
 bool docking=false; qint64 dockId=0; bool closing=false;
 QNetworkAccessManager net{this};
 QComboBox *st=nullptr; QLabel *link=nullptr;
 std::array<QWidget*,2> demoRoutes{},liveRoutes{};
 std::array<QGridLayout*,2> grids{};
 std::array<QLabel*,2> freq{},states{};
 std::array<QPushButton*,2> locks{},slices{};
 std::array<QAction*,2> tests{};
 QUrl base; bool live=false,busy=false,armed=false; bool chosenByUser=false;
 static int num(QJsonValue v){return v.toVariant().toInt();}
 static bool flag(QJsonValue v){return v.isBool()?v.toBool():QStringList{"1","true","yes"}.contains(v.toVariant().toString().toLower());}
 static QString str(QJsonObject o,QStringList keys){for(auto k:keys){auto v=o.value(k).toVariant().toString();if(!v.isEmpty())return v;}return {};}
 static int ident(QString s){auto m=QRegularExpression("(\\d+)$").match(s);return m.hasMatch()?m.captured(1).toInt():0;}
 void request(QString path,QByteArray body,std::function<void(QJsonObject,bool)> done,QUrlQuery query=QUrlQuery()){
 QUrl u=base;u.setPath(path);u.setQuery(query);QNetworkRequest req(u);req.setTransferTimeout(4000);req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
 QNetworkReply *reply;if(body.isEmpty())reply=net.get(req);else{req.setHeader(QNetworkRequest::ContentTypeHeader,"application/x-www-form-urlencoded");reply=net.post(req,body);}
 connect(reply,&QNetworkReply::finished,this,[reply,done](){auto doc=QJsonDocument::fromJson(reply->readAll());bool ok=reply->error()==QNetworkReply::NoError&&doc.isObject();reply->deleteLater();done(doc.object(),ok);});
 }
 // H145 FrequencyNormalizer::toLF: the profile key is not the tuned frequency.
 static int bandKey(int khz){
  static constexpr int bands[][3]={
   {1800,2000,1800},{3500,4000,3500},{5351,5366,5000},{7000,7300,7000},
   {10100,10150,10100},{14000,14350,14000},{18068,18168,18068},
   {21000,21450,21000},{24890,24990,24890},{28000,29700,28000},
   {50000,54000,50000},{70000,70500,70000}
  };
  for(const auto &b:bands) if(khz>=b[0] && khz<=b[1]) return b[2];
  return 0;
 }
 static bool sameOwner(const QJsonObject &o,int sid,int radio,int lf){
  return sid>0 && lf>0 && num(o.value("station"))==sid &&
         num(o.value("radio"))==radio && num(o.value("lf"))==lf;
 }
 static bool isTx(const QJsonObject &o){
  return flag(o.value("tx"))||flag(o.value("isTX"))||flag(o.value("isTx"))||flag(o.value("transmitting"));
 }
 static double rxKHz(const QJsonObject &o){
  if(o.contains("valid")&&!flag(o.value("valid"))) return 0;
  return str(o,{"rxKHz","rx_khz","rxKhz","freqKHz","frequencyKHz","frequency_khz"}).toDouble();
 }
 static int radioBand(const QJsonObject &o){
  double k=rxKHz(o);
  if(!(k>0 && k<=71000)) return 0;
  if(isTx(o) && num(o.value("txKHz"))>0) k=num(o.value("txKHz"));
  return k>71000 ? 0 : bandKey(qRound(k));
 }
 std::array<QJsonObject,2> radiosNow{};
 int generation=0;
 // One outstanding HTTP operation, including writes. A slow server sets the pace.
 QTimer pollTimer{this};
 QElapsedTimer clockLive;
 qint64 cycleStart=0;
 static constexpr int stationMs=350;
 rsc::SharedWatch watch;
 qint64 retryLiveAfter=0;
 static qint64 revisionOf(const QJsonObject &o){
  auto v=o.value("slotRevision");
  const double d=v.toDouble(-1);
  return v.isDouble() && d>=0 && d<=4294967295.0 && std::floor(d)==d ? qint64(d) : -1;
 }
 std::array<qint64,2> dueAt{};
 std::array<bool,2> urgent{};
 static bool changedRoute(const QJsonObject &before,const QJsonObject &now){
  for(const char *key:{"antennaState","antennaStatus","antenna_state","rxAntenna","txAntenna","routingMode"})
   if(before.value(key)!=now.value(key))return true;
  return false;
 }
 // Only refresh the oldest expired grid in the background. A changed LF takes priority.
 static int pickRoute(const std::array<int,2> &bands,const std::array<bool,2> &changed,
                      const std::array<qint64,2> &deadlines,qint64 now,bool allowBackground){
  for(int r=0;r<2;++r)if(bands[r] && changed[r])return r;
  int pick=-1;
  if(allowBackground)for(int r=0;r<2;++r)
   if(bands[r] && now>=deadlines[r] && (pick<0||deadlines[r]<deadlines[pick]))pick=r;
  return pick;
 }
 void finishPoll(int delay=0){
  busy=false;
  if(!live||closing)return;
  // Never run catch-up bursts after a slow reply; leave idle time on the Teensy.
  const qint64 spent=clockLive.elapsed()-cycleStart;
  const int rest=spent>=stationMs?150:qMax(100,stationMs-int(spent));
  pollTimer.start(delay>0?delay:rest);
 }
 // A view belongs to one STN, one panel and one LF. Never use it to issue
 // commands without fresh confirmation after a failed poll or a transition.
 struct View {
  int sid=0,lf=0,rx=-1,txid=-1;
  bool control=false;
  QJsonArray rows;
  bool operator==(const View &) const = default;
 };
 std::array<View,2> shown{};
 std::array<std::array<QList<RouteButton*>,2>,2> buttons{};
 QPointer<RouteButton> pending;
 int pendingRadio=-1;
 void endWait(int r){
  if(pendingRadio!=r)return;
  if(pending)pending->setWaiting(false);
  pending.clear();
  pendingRadio=-1;
 }
 std::array<bool,2> stalePanel{};
 void refreshLook(int r,bool on,bool last=false){
  stalePanel[r]=last;
  for(const auto &row:buttons[r])for(auto *button:row)button->setReading(on,last);
 }
 void clearGrid(int r){
  endWait(r);
  buttons[r]={};
  for(int col=1;col<grids[r]->columnCount();++col)grids[r]->setColumnStretch(col,0);
  shown[r]=View{};watch.view[r]={};
  stalePanel[r]=false;
  while(grids[r]->count()>0){
   auto *item=grids[r]->takeAt(0);
   delete item->widget();
   delete item;
  }
  liveRoutes[r]->setEnabled(false);
 }
 void resetLive(QString status){
  watch={};retryLiveAfter=0;
  radiosNow={};dueAt={};urgent={};
  for(int r=0;r<2;++r){
   clearGrid(r);
   freq[r]->setText(QString("R%1 · —").arg(r+1));
   states[r]->setText(status);
  }
  link->setText("● LIVE / "+status);
 }
 void hold(int r,const QString &reason){
  endWait(r);
  refreshLook(r,false,true);
  liveRoutes[r]->setEnabled(false);
  states[r]->setText(shown[r].lf ? QString("LAST · ")+reason : reason);
 }
 void lostStation(const QString &status){
  watch={};retryLiveAfter=0;
  radiosNow={};dueAt={};urgent={};
  for(int r=0;r<2;++r){
   hold(r,status);
   freq[r]->setText(QString("R%1 · —").arg(r+1));
  }
  link->setText("● LIVE / "+status);
 }
 void poll(){
  if(!live||busy||closing)return;
  pollTimer.stop();
  cycleStart=clockLive.elapsed();
  busy=true;
  const int ticket=generation;
  // With another station online, alternate lightweight live and station reads.
  // Never run a second timer, overlap requests or send commands from this path.
  const int current=st->currentData().toInt();
  bool eligible=false;
  for(int r=0;r<2;++r){
   if(!radioBand(radiosNow[r]))continue;
   if(!dueAt[r] || stalePanel[r] || isTx(radiosNow[r]) || shown[r].sid!=current ||
      shown[r].lf!=radioBand(radiosNow[r])){eligible=false;break;}
   eligible=true;
  }
  if(watch.useProbe(pendingRadio>=0,eligible && cycleStart>=retryLiveAfter)){
   request("/api/profile-live",{},[this,ticket,current](QJsonObject data,bool ok){
    if(closing){busy=false;return;}
    if(ticket!=generation||current!=st->currentData().toInt()){busy=false;poll();return;}
    if(!ok){
     lostStation("LIVE ERROR");retryLiveAfter=clockLive.elapsed()+15000;
     finishPoll(1200);return;
    }
    const auto rev=revisionOf(data);
    if(rev<0 || !data.value("activeContexts").isArray()){
     retryLiveAfter=clockLive.elapsed()+15000;
     // Legacy endpoint: rely on scheduled reads, not an inferred release.
     for(int r=0;r<2;++r)if(radioBand(radiosNow[r]))
      dueAt[r]=qMin(dueAt[r],clockLive.elapsed()+1500);
     finishPoll();return;
    }
    std::array<int,2> count{};
    rsc::SharedWatch::Paths peers;
    bool mismatch=false;
    for(const auto &item:data.value("activeContexts").toArray()){
     const auto o=item.toObject();
     const int sid=num(o.value("station")),n=num(o.value("radio")),lf=num(o.value("lf"));
     if(sid<1||sid>16||n<1||n>2||lf<=0||!o.value("tx").isBool()){mismatch=true;break;}
     if(sid!=current){peers.emplace_back(sid,n,lf,isTx(o));continue;}
     if(++count[n-1]!=1 || lf!=radioBand(radiosNow[n-1]) || isTx(o)!=isTx(radiosNow[n-1]))mismatch=true;
    }
    const auto changed=watch.changed(rev,peers);
    bool reload=false;
    for(int r=0;r<2;++r){
     if(!radioBand(radiosNow[r]))continue;
     if(mismatch || count[r]!=1 || changed[r]){
      // Never use the heartbeat as an antenna list or an authorisation.
      dueAt[r]=0;reload=true;
      refreshLook(r,true);liveRoutes[r]->setEnabled(false);states[r]->setText("WAIT");
     }
    }
    // Always check /stations (LF, station, TX) before reading fresh routes.
    finishPoll(reload?120:0);
   });
   return;
  }
  request("/api/stations",{},[this,ticket](QJsonObject data,bool ok){
   if(ticket!=generation){busy=false;poll();return;}
   if(!ok){lostStation("OFFLINE");finishPoll(2000);return;}
   link->setToolTip(QString("GET stations: %1 ms").arg(clockLive.elapsed()-cycleStart));
   auto arr=data.value("routedStations").toArray();
   if(arr.isEmpty())arr=data.value("routed_stations").toArray();
   const int old=st->currentData().toInt();
   QMap<int,QJsonObject> online;
   QSet<int> assigned,duplicates;
   for(const auto v:arr){
    auto o=v.toObject();
    int id=ident(str(o,{"station","id","stationLabel","label","name"}));
    if(id<1||id>16)continue;
    assigned.insert(id);
    if(!(o.contains("online")?flag(o.value("online")):flag(o.value("connected"))||flag(o.value("available"))))continue;
    if(online.contains(id))duplicates.insert(id);
    online.insert(id,o);
   }
   if(old>0)assigned.insert(old);
   {
    QSignalBlocker block(st);
    for(int id=1;id<=16;++id)
     if(assigned.contains(id)&&st->findData(id)<0)st->addItem(QString("STN %1").arg(id),id);
    // Keep an explicit selection even if this station temporarily drops out.
    if(!chosenByUser&&!online.isEmpty()){
     if(!online.contains(old)&&!armed)st->setCurrentIndex(st->findData(online.firstKey()));
     chosenByUser=true;
    }
   }
   const int sid=st->currentData().toInt();
   if(!online.contains(sid)||duplicates.contains(sid)){
    finishPoll(1000);
    lostStation(duplicates.contains(sid)?"STN CONFLICT":arr.isEmpty()?"NO STN":"STN OFFLINE");
    return;
   }
   watch.afterStations(online.size()>1);
   auto selected=online.value(sid);
   auto rows=selected.value("radios").toArray();
   if(rows.isEmpty())rows=selected.value("radio").toArray();
   auto previousRadios=radiosNow; radiosNow={};
   std::array<int,2> seen{};
   for(const auto v:rows){
    auto o=v.toObject();
    int n=ident(str(o,{"id","radio","radioNr","radioName","name"}));
    if(n==1||n==2){
     if(++seen[n-1]==1)radiosNow[n-1]=o;
     else radiosNow[n-1]=QJsonObject();
    }
   }
   link->setText(armed?"● LIVE / CONTROL":"● LIVE / MONITOR");
   for(int r=0;r<2;++r){
    const auto &radio=radiosNow[r];
    double khz=rxKHz(radio);
    const int lf=radioBand(radio);
    const bool contextChanged=radioBand(previousRadios[r])!=lf || isTx(previousRadios[r])!=isTx(radio);
    if(!lf||contextChanged)dueAt[r]=0;
    urgent[r]=lf && (contextChanged || changedRoute(previousRadios[r],radio) || dueAt[r]==0);
    if(!lf){
     hold(r,seen[r]>1?"CONFLICT":khz<=0?"NO DATA":"OUT OF BAND");
    }else if(urgent[r]){
     // Never display the old band's routes beside the new frequency.
     if(shown[r].sid!=sid || shown[r].lf!=lf){
      clearGrid(r);
      grids[r]->addWidget(new QLabel(QString("…  %1 kHz").arg(lf)),0,0,2,2);
     }
     if(shown[r].lf && !isTx(radio) && !stalePanel[r]){
      // During a normal read-back keep the last confirmed colours, not the
      // disabled palette. A failed GET still goes through hold().
      refreshLook(r,true);
      liveRoutes[r]->setEnabled(false);
      states[r]->setText("WAIT");
     }else hold(r,"WAIT");
    }
    freq[r]->setText(khz>0?QString("R%1 · %2 kHz %3").arg(r+1).arg(khz,0,'f',3).arg(str(radio,{"mode","radioMode","radio_mode"})):QString("R%1 · —").arg(r+1));
    if(isTx(radio)){states[r]->setText("TX");liveRoutes[r]->setEnabled(false);}
   }
   fetchRoutes(sid,ticket,true);
  });
 }
 // H145 returns one effective context per GET. Serialize requests on the Teensy.
 void fetchRoutes(int sid,int ticket,bool allowBackground){
  if(ticket!=generation||sid!=st->currentData().toInt()){busy=false;poll();return;}
  const qint64 began=clockLive.elapsed();
  // Read back the requested panel first, still one request at a time.
  const int r=(pendingRadio>=0 && urgent[pendingRadio] && radioBand(radiosNow[pendingRadio]))
               ? pendingRadio : pickRoute({radioBand(radiosNow[0]),radioBand(radiosNow[1])},
                        urgent,dueAt,began,allowBackground);
  if(r<0){finishPoll();return;}
  urgent[r]=false;
  const int lf=radioBand(radiosNow[r]);
  QUrlQuery query;
  query.addQueryItem("station",QString::number(sid));
  query.addQueryItem("radio",QString::number(r+1));
  query.addQueryItem("lf",QString::number(lf));
  request("/api/profile-antennas",{},[this,sid,r,lf,ticket,began](QJsonObject result,bool ok){
   if(ticket!=generation||sid!=st->currentData().toInt()){busy=false;poll();return;}
   const auto finished=clockLive.elapsed();
   states[r]->setToolTip(QString("R%1 · GET profile: %2 ms · ciclo: %3 ms")
                         .arg(r+1).arg(finished-began).arg(finished-cycleStart));
   bool ready=false;
   if(!ok) hold(r,"PROFILE ERROR");
   else if(result.contains("profileLoaded")&&!flag(result.value("profileLoaded"))) hold(r,"NO PROFILE");
   else{
    QJsonObject ctx;
    for(const auto v:result.value("effectiveContexts").toArray()){
     const auto o=v.toObject();
     if(!sameOwner(o,sid,r+1,lf))continue;
     if(!ctx.isEmpty()){ctx=QJsonObject();break;}
     ctx=o;
    }
    if(ctx.isEmpty())hold(r,"NO CONTEXT");
    else if(ctx.value("antennas").toArray().isEmpty())hold(r,"NO ANT");
    else if(renderRoutes(sid,r,lf,ctx,result))ready=true;
    else hold(r,"BAD ANT");
   }
   // Never cache across STN/R/LF changes. Refresh unchanged routes as a
   // fallback for interlocks or selections changed by another client.
   // One prompt retry if the new context is not ready yet, then back off.
   const int refreshMs=ready?watch.fallback(r,armed):((ok && !dueAt[r])?450:2000);
   dueAt[r]=finished+refreshMs;
   fetchRoutes(sid,ticket,false);
  },query);
 }
 bool renderRoutes(int sid,int r,int lf,const QJsonObject &ctx,const QJsonObject &profile){
  auto *g=grids[r];
  const auto radio=radiosNow[r];
  const bool tx=isTx(radio)||isTx(ctx);
  const auto state=str(radio,{"antennaState","antennaStatus","antenna_state"});
  const bool mismatch=state=="FREQUENCY_MISMATCH"||state=="FREQ_MISMATCH";
  const bool passive=state=="MONITOR_ONLY"||state=="PASSIVE_ONLY";
  const bool unresolved=state.startsWith("NO_MOAS")||state.contains("SNAPSHOT")||state=="NO_RADIO_DATA";
  const bool valid=radioBand(radio)==lf && !mismatch && !passive && !unresolved;
  states[r]->setText(tx?"TX":mismatch?"FREQ MISMATCH":passive?"MONITOR ONLY":unresolved?"NO SNAPSHOT":"LIVE");
  int rx=-1,txid=-1;
  for(const auto v:profile.value("slots").toArray()){
   auto o=v.toObject();
   if(!sameOwner(o,sid,r+1,lf))continue;
   if(flag(o.value("rxFound")))rx=num(o.value("rxId"));
   if(flag(o.value("txFound")))txid=num(o.value("txId"));
  }
  // Compare only content used by this panel. Identical replies must not
  // delete widgets (including a button held down during a background GET).
  const auto rows=ctx.value("antennas").toArray();
  const View next{sid,lf,rx,txid,armed&&valid&&!tx,rows};
  bool blocked=false,otherOwner=false;
  for(const auto v:rows){
   const auto o=v.toObject();
   if(flag(o.value("available")))continue;
   blocked=true;
   const int owner=num(o.value("ownerStation"));
   if(owner>0 && owner!=sid)otherOwner=true;
  }
  // Accept the bookmark only for a valid panel, also on an unchanged paint.
  endWait(r);
  refreshLook(r,false);
  if(shown[r]==next){
   watch.accepted(r,revisionOf(profile),blocked,otherOwner);
   liveRoutes[r]->setEnabled(valid&&!tx);
   return true;
  }
  std::array<QList<QJsonObject>,2> items;
  for(const auto v:rows){
   const auto o=v.toObject();
   bool idOK=false;
   const int id=o.value("id").toVariant().toInt(&idOK);
   if(!idOK||id<0)continue;
   if(!flag(o.value("rxOnly"))&&!flag(o.value("RXOnly")))items[0].append(o);
   if(!flag(o.value("txOnly"))&&!flag(o.value("TXOnly")))items[1].append(o);
  }
  if(items[0].isEmpty()&&items[1].isEmpty())return false;
  // A change of selection, availability or interlock is not a layout change.
  // Keep the existing widgets and the original click targets in that case.
  bool reuse=shown[r].sid==sid && shown[r].lf==lf;
  for(int j=0;j<2 && reuse;++j){
   const auto &row=buttons[r][j];
   reuse=row.size()==items[j].size();
   for(int k=0;reuse && k<int(row.size());++k)
    reuse=row[k]->antennaId==num(items[j][k].value("id"));
  }
  if(!reuse){
   clearGrid(r);
   const int columns=int(qMax(items[0].size(),items[1].size()));
   for(int col=1;col<=columns;++col)g->setColumnStretch(col,1);
  }
  watch.accepted(r,revisionOf(profile),blocked,otherOwner);
  // Observe only actual interlock changes. Log IDs, not URL, IP or labels.
  if(reuse){
   QHash<int,QJsonObject> prior;
   for(const auto &previous:shown[r].rows){
    auto old=previous.toObject();
    prior.insert(num(old.value("id")),old);
   }
   for(const auto &entry:rows){
    const auto now=entry.toObject();
    const int id=num(now.value("id"));
    if(!prior.contains(id))continue;
    const auto old=prior.value(id);
    if(old.value("available")==now.value("available") &&
       old.value("ownerStation")==now.value("ownerStation") &&
       old.value("ownerRadio")==now.value("ownerRadio") &&
       old.value("reason")==now.value("reason"))continue;
    qInfo().noquote()<<QDateTime::currentDateTime().toString(Qt::ISODateWithMs)
      <<"AVAIL S"<<sid<<"R"<<r+1<<"lf"<<lf<<"id"<<id<<"rev"<<revisionOf(profile)
      <<"available"<<now.value("available")<<"owner"<<num(now.value("ownerStation"))
      <<num(now.value("ownerRadio"))<<"reason"<<now.value("reason");
   }
  }
  shown[r]=next;
  for(int j=0;j<2;j++){
   if(!reuse){
    auto *label=new QLabel(j?"RX":"TX");
    label->setStyleSheet(j?"color:#639fea":"color:#f36a66");
    g->addWidget(label,j,0);
   }
   int col=1;
   for(const auto &o:items[j]){
    const int id=num(o.value("id"));
    QString name=str(o,{"shortName","ShortName","shortLabel","short","longName","LongName","name","label"});
    if(name.isEmpty())name=QString("ID %1").arg(id);
    auto *b=reuse?buttons[r][j][col-1]:new RouteButton(name);
    if(!reuse){
     b->setCheckable(true);
     buttons[r][j].append(b);
     g->addWidget(b,j,col);
    }else if(b->text()!=name){
     b->setText(name);
     b->setAccessibleName(name);
    }
    ++col;
    const int authoritative=j?rx:txid;
    const bool selected=authoritative>=0?authoritative==id:flag(o.value(j?"rxSelected":"txSelected"));
    b->applyRoute(id,flag(o.value("available")),next.control,selected,reuse);
    auto reason=str(o,{"reason","availabilityReason"});
    const int owner=num(o.value("ownerStation")),ownerRadio=num(o.value("ownerRadio"));
    if(!flag(o.value("available")) && owner>0 && ownerRadio>0)
     reason+=QString("  S%1/R%2").arg(owner).arg(ownerRadio);
    b->setToolTip(reason.isEmpty()?name:name+" · "+reason);
    if(reuse)continue; // Already connected once for this STN/radio/LF/ID/mode.
    connect(b,&QPushButton::clicked,this,[this,sid,r,lf,id,j,b](){
     if(!armed||busy||!live||st->currentData().toInt()!=sid||!b->isEnabled()||
        shown[r].sid!=sid||shown[r].lf!=lf||!shown[r].control||
        isTx(radiosNow[r])||radioBand(radiosNow[r])!=lf)return;
     busy=true;
     pending=b;
     pendingRadio=r;
     b->setWaiting(true);
     for(int panel=0;panel<2;++panel){
      if(liveRoutes[panel]->isEnabled())refreshLook(panel,true);
      liveRoutes[panel]->setEnabled(false);
     }
     QUrlQuery q;
     q.addQueryItem("station",QString::number(sid));
     q.addQueryItem("radio",QString::number(r+1));
     q.addQueryItem("lf",QString::number(lf));
     q.addQueryItem("id",QString::number(id));
     q.addQueryItem("mode",j?"RX":"TX");
     request("/api/profile-antennas/select-effective",q.toString(QUrl::FullyEncoded).toUtf8(),
       [this,r](QJsonObject o,bool ok){
        busy=false;
        watch.probeNext=false;dueAt={};
        if(!ok||!flag(o.value("ok"))){
         endWait(r);
         link->setToolTip(str(o,{"error","reason"}));
        }
        poll();
       });
    });
   }
   if(!reuse&&col==1)g->addWidget(new QLabel("—"),j,1);
  }
  liveRoutes[r]->setEnabled(valid&&!tx);
  return true;
 }
 QSettings settings{"RSC","AntennaToolbar"};
public:
 Toolbar(){
  // Same non-native widget metrics and stylesheet on both desktop platforms.
  if(!QApplication::style()->objectName().contains("fusion",Qt::CaseInsensitive))
   QApplication::setStyle("Fusion");
 setWindowTitle("RSC Antenna Toolbar v0.4.7 — DEMO"); setWindowFlags(Qt::Window | Qt::FramelessWindowHint); setMinimumWidth(800);
 auto *root=new QVBoxLayout(this); root->setContentsMargins(5,3,5,3); root->setSpacing(3);
 auto *top=new QHBoxLayout; top->setSpacing(4); root->addLayout(top); auto *grip=new QLabel("RSC  Antenna Control  ·  v0.4.7"); grip->setStyleSheet("color:#58bfdc;font-weight:bold;"); grip->setCursor(Qt::SizeAllCursor); grip->installEventFilter(this); top->addWidget(grip);
 auto *station=new QComboBox; for(int i=1;i<=3;++i)station->addItem(QString("STN %1").arg(i),i); top->addWidget(station);st=station; top->addStretch();
 auto *demo=new QLabel("● DEMO / OFFLINE"); demo->setStyleSheet("color:#d5b66d"); top->addWidget(demo);link=demo;
 auto *pin=new QPushButton("Pin"); pin->setCheckable(true); top->addWidget(pin);
 connect(pin,&QPushButton::toggled,this,[this](bool b){setWindowFlag(Qt::WindowStaysOnTopHint,b);show();});
 auto *single=new QPushButton("1 Radio"); single->setCheckable(true); top->addWidget(single); auto *dock=new QPushButton("Dock");
 dock->setCheckable(true);
 top->addWidget(dock);
 auto *timer=new QTimer(this);
 timer->setInterval(350);
 auto track=[this,dock](){
  if(!docking || closing) return;
  auto q=dockWindow(visibleWindows(),dockId);
  if(q.isEmpty()){
   dock->setText("Dock …");
   dock->setToolTip("Waiting for a visible window on this desktop. Use the gear menu to choose a window.");
   return;
  }
  dock->setText("Dock ✓");
  auto *scr=QGuiApplication::screenAt(q.center());
  if(!scr) scr=screen();
  if(!scr) return;
  auto target=dockPosition(q,scr->availableGeometry(),minimumWidth(),height());
  dock->setToolTip(target.intersects(q) ? "No room below: shorten the SDR window or use Pin." : "Following window. Click to detach.");
  if(geometry()!=target) setGeometry(target);
 };
 connect(timer,&QTimer::timeout,this,track);
 connect(dock,&QPushButton::toggled,this,[this,dock,timer,track](bool enabled){
  docking=enabled;
  if(enabled){
   track();
   timer->start();
  }else{
   timer->stop();
   dockId=0;
   dock->setText("Dock");
   dock->setToolTip("Follow AetherSDR");
  }
 });
#if !defined(Q_OS_MAC) && !defined(Q_OS_WIN)
 dock->setEnabled(false);
 dock->setToolTip("Auto Dock requires macOS");
#endif
 auto *menu=new QPushButton("⚙"); top->addWidget(menu); auto *m=new QMenu(menu);
#if defined(Q_OS_MAC) || defined(Q_OS_WIN)
 m->addAction("Dock to window…",this,[this,dock,track](){
  const auto windows=visibleWindows();
  if(windows.isEmpty()){
   QMessageBox::information(this,"Auto Dock","No regular windows found. Open AetherSDR on this desktop, outside full screen.");
   return;
  }
  QStringList labels;
  for(const auto &w:windows){
   labels.append(QString("%1  ·  %2 × %3  ·  #%4").arg(w.owner).arg(w.rect.width()).arg(w.rect.height()).arg(w.id));
  }
  bool ok=false;
  auto choice=QInputDialog::getItem(this,"Auto Dock","Select the main AetherSDR window:",labels,0,false,&ok);
  auto i=labels.indexOf(choice);
  if(!ok || i<0) return;
  dockId=windows.at(i).id;
  if(docking) track(); else dock->setChecked(true);
 });
#endif
  m->addAction("Fit screen width",this,[this,dock](){dock->setChecked(false);auto a=screen()->availableGeometry();setGeometry(a.x(),a.bottom()-height()+1,a.width(),height());}); m->addAction("Restore compact width",this,[this,dock](){dock->setChecked(false);resize(1050,height());}); menu->setMenu(m); auto *close=new QPushButton("×");top->addWidget(close);connect(close,&QPushButton::clicked,this,&QWidget::close);
 auto *row=new QHBoxLayout; root->addLayout(row); row->setSpacing(5);
 for(int r=0;r<2;r++){
 auto *p=new QFrame; panels[r]=p; p->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); p->setObjectName("panel"); row->addWidget(p,1);
 auto *v=new QVBoxLayout(p);v->setContentsMargins(4,2,4,2);v->setSpacing(2);
 auto *head=new QHBoxLayout;head->setSpacing(4);v->addLayout(head);auto *slice=new QPushButton; auto *sliceMenu=new QMenu(slice);
 slice->setMenu(sliceMenu);slice->setMinimumWidth(38);
 const QStringList letters{"A","B","C","D","E","F","G","H"};
 const QStringList colors{"#56b4ed","#e742de","#65d78c","#f5e522","#ee8d42","#aa8cf0","#8bd9df","#d1d6de"};
 auto select=[slice,letters,colors](int i){slice->setText(letters[i]+"  ▾");slice->setStyleSheet("QPushButton{background:"+colors[i]+";color:#10131f;font-weight:bold;padding:1px 5px;} QPushButton::menu-indicator{width:0px;image:none;}");};
 sliceMenu->setStyleSheet("QMenu{background:#101b29;color:#e3edf6;border:1px solid #365069;padding:3px;} QMenu::item{padding:5px 22px 5px 8px;min-width:65px;} QMenu::item:selected{background:#087eb7;color:white;}");
 auto *sliceGroup=new QActionGroup(sliceMenu);sliceGroup->setExclusive(true);
 for(int i=0;i<letters.size();++i){QPixmap swatch(12,12);swatch.fill(QColor(colors[i]));auto *action=sliceMenu->addAction(QIcon(swatch),"Slice "+letters[i]);action->setCheckable(true);sliceGroup->addAction(action);action->setChecked(i==(r?1:0));connect(action,&QAction::triggered,slice,[select,i](){select(i);});}
 select(r?1:0);head->addWidget(slice);slices[r]=slice;
 freq[r]=new QLabel(r?"R2  ·  21.200.000  USB":"R1  ·  3.833.400  USB");head->addWidget(freq[r]);head->addStretch();
 auto *lock=new QPushButton("LOCK");lock->setToolTip("Manual lock (demo)");lock->setCheckable(true);head->addWidget(lock);locks[r]=lock;auto *ptt=new QPushButton("PTT TEST");ptt->setCheckable(true);ptt->hide(); auto *test=m->addAction(r?"Simulate PTT R2":"Simulate PTT R1");test->setCheckable(true);tests[r]=test;connect(test,&QAction::toggled,ptt,&QPushButton::setChecked);connect(ptt,&QPushButton::toggled,test,&QAction::setChecked);
 auto *status=new QLabel("READY");head->addWidget(status);states[r]=status;
 auto *routes=new QWidget;demoRoutes[r]=routes;v->addWidget(routes);liveRoutes[r]=new QWidget;grids[r]=new QGridLayout(liveRoutes[r]);grids[r]->setContentsMargins(0,0,0,0);grids[r]->setSpacing(2);v->addWidget(liveRoutes[r]);liveRoutes[r]->hide();auto *g=new QGridLayout(routes);g->setContentsMargins(0,0,0,0);g->setSpacing(2);
 for(int j=0;j<2;j++){auto *label=new QLabel(j?"RX":"TX");label->setStyleSheet(j?"color:#639fea;font-weight:bold;":"color:#f36a66;font-weight:bold;");g->addWidget(label,j,0);auto *group=new QButtonGroup(routes);group->setExclusive(true);QStringList names=r?(j?QStringList{"SAME TX","15m EU","15m NA","15m SA","15m AS"}:QStringList{"15m EU","15m NA","15m SA","15m AS","15m VERT"}):(j?QStringList{"SAME TX","80m BVG NE","80m BVG SW","80m BVG NW","80m BVG SE"}:QStringList{"80m V NW","80m V NE","80m V SW","80m V SE","80m DIPOLE"});for(int i=0;i<names.size();i++){auto *b=new RouteButton(names[i]);b->setToolTip(names[i]);b->setCheckable(true);group->addButton(b,i);g->addWidget(b,j,i+1);b->setChecked(i==(j?0:r));}connect(station,&QComboBox::currentIndexChanged,group,[group,r,j](int){group->button(j?0:r)->setChecked(true);});}
 auto refresh=[=](){routes->setEnabled(!lock->isChecked()&&!ptt->isChecked());status->setText(ptt->isChecked()?"INHIBIT":lock->isChecked()?"LOCKED":"READY");};connect(lock,&QPushButton::toggled,p,refresh);connect(ptt,&QPushButton::toggled,p,refresh);connect(station,&QComboBox::currentIndexChanged,p,[=](int){lock->setChecked(false);ptt->setChecked(false);});
 }
 auto *control=m->addAction("Enable LIVE antenna control");control->setCheckable(true);control->setEnabled(false);
 connect(control,&QAction::toggled,this,[this](bool b){armed=b;++generation;watch.probeNext=false;dueAt={};for(auto w:liveRoutes)w->setEnabled(false);poll();});
 m->addAction("Connect RSC Server",this,[this,control](){if(busy)return;bool ok=false;auto host=QInputDialog::getText(this,"RSC Server","Server IP or hostname:",QLineEdit::Normal,settings.value("server","192.168.1.100").toString(),&ok).trimmed();if(!ok||host.isEmpty())return;QUrl u("http://"+host);if(!u.isValid()||u.host().isEmpty()||!u.userInfo().isEmpty()||!u.path().isEmpty())return;base=u;settings.setValue("server",host);live=true;armed=false;{QSignalBlocker block(control);control->setChecked(false);}control->setEnabled(true);for(int r=0;r<2;r++){demoRoutes[r]->hide();liveRoutes[r]->show();locks[r]->hide();slices[r]->hide();tests[r]->setEnabled(false);}resetLive("WAIT");poll();});
 clockLive.start();
 pollTimer.setSingleShot(true);
 pollTimer.setTimerType(Qt::PreciseTimer);
 connect(&pollTimer,&QTimer::timeout,this,[this](){poll();});
 connect(st,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this,control](int){
  chosenByUser=true;
  if(!live){
   link->setText("● DEMO / Connect RSC Server");
   return;
  }
  ++generation;
  {QSignalBlocker block(control);control->setChecked(false);}
  armed=false;
  resetLive("WAIT");
  poll();
 });
 connect(single,&QPushButton::toggled,this,[this](bool b){panels[1]->setVisible(!b);});
 setStyleSheet("QWidget{background:#0d1722;color:#dce7ef;font-size:12px;} QFrame#panel{background:#10131f;border:1px solid #344b60;border-radius:3px;} QPushButton,QComboBox{background:#1d3043;border:1px solid #365069;border-radius:2px;padding:2px 6px;min-height:14px;font-weight:medium;} QPushButton#route{padding:1px 2px;} QPushButton:checked{background:#087eb7;border-color:#42b4e6;} QPushButton:disabled{color:#536273;} QLabel{background:transparent;} QMenu{background:#182939;color:#dce7ef;} QMenu::item:selected{background:#087eb7;}");
 auto *handle=new QLabel("↔");
 handle->setCursor(Qt::SizeHorCursor);
 handle->setToolTip("Drag to resize the toolbar with Dock off");
 handle->setMinimumWidth(16);
 top->addWidget(handle);
 connect(dock,&QPushButton::toggled,handle,&QWidget::setDisabled);
 handle->installEventFilter(this);
 widthGrip=handle;
 resize(1050,100);restoreGeometry(settings.value("geometryV03").toByteArray());
 }
 QLabel *widthGrip=nullptr;
 int dragStart=0,dragWidth=0;
 bool eventFilter(QObject *obj,QEvent *event) override {
  if(obj==widthGrip){
   if(event->type()==QEvent::MouseButtonRelease)dragWidth=0;
   if(!docking && event->type()==QEvent::MouseButtonPress){
    auto *e=static_cast<QMouseEvent*>(event);
    if(e->button()==Qt::LeftButton){
     dragStart=qRound(e->globalPosition().x());
     dragWidth=width();
     return true;
    }
   }
   if(!docking && dragWidth && event->type()==QEvent::MouseMove){
    auto *e=static_cast<QMouseEvent*>(event);
    if(e->buttons()&Qt::LeftButton){
     resize(qMax(minimumWidth(),dragWidth+qRound(e->globalPosition().x())-dragStart),height());
     return true;
    }
   }
   return QWidget::eventFilter(obj,event);
  }
  if(!docking && event->type()==QEvent::MouseButtonPress){auto *e=static_cast<QMouseEvent*>(event);if(e->button()==Qt::LeftButton && windowHandle()){windowHandle()->startSystemMove();return true;}}return QWidget::eventFilter(obj,event);}
 void closeEvent(QCloseEvent *e) override{closing=true;settings.setValue("geometryV03",saveGeometry());QWidget::closeEvent(e);QApplication::quit();}
};
#ifdef RSC_OFFLINE_PANE_TEST
#include "tests/QtPanel.inc"
#else
int main(int argc,char **argv){QApplication app(argc,argv);
 app.setQuitOnLastWindowClosed(false);
 Toolbar w;
 w.show();
 // Explicit offline start check after deployment. No route or connection.
 if(app.arguments().contains("--offline-check")){
  app.processEvents();
  return w.isVisible() && !w.grab().isNull() ? 0 : 1;
 }
 return app.exec();}
#endif
