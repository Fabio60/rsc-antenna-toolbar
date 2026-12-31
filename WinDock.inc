// Only top-level window metadata, no input hooks or control of other apps.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

static QRect toolbarLogicalRect(HWND hwnd){
 RECT rc{};
 if(FAILED(DwmGetWindowAttribute(hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,&rc,sizeof(rc)))
    && !GetWindowRect(hwnd,&rc)) return {};
 MONITORINFOEXW mi{};
 mi.cbSize=sizeof(mi);
 if(!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),
                     reinterpret_cast<MONITORINFO*>(&mi))) return {};
 // Qt's Windows screen origins are native, sizes are in device independent pixels.
 auto dev=QString::fromWCharArray(mi.szDevice).section('\\',-1);
 const auto screens=QGuiApplication::screens();
 for(auto *s:screens){
  auto origin=s->geometry().topLeft();
  if(s->name().section('\\',-1).compare(dev,Qt::CaseInsensitive)!=0 &&
     origin!=QPoint(mi.rcMonitor.left,mi.rcMonitor.top))continue;
  const auto ratio=s->devicePixelRatio();
  return QRect(origin+QPoint(qRound((rc.left-mi.rcMonitor.left)/ratio),
                            qRound((rc.top-mi.rcMonitor.top)/ratio)),
               QSize(qRound((rc.right-rc.left)/ratio),qRound((rc.bottom-rc.top)/ratio)));
 }
 return {};
}
static BOOL CALLBACK toolbarEnumWindow(HWND hwnd,LPARAM data){
 if(!IsWindowVisible(hwnd)||IsIconic(hwnd)||GetWindow(hwnd,GW_OWNER))return TRUE;
 if(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)return TRUE;
 DWORD pid=0;
 GetWindowThreadProcessId(hwnd,&pid);
 if(!pid||pid==GetCurrentProcessId())return TRUE;
 DWORD cloaked=0;
 if(SUCCEEDED(DwmGetWindowAttribute(hwnd,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return TRUE;
 wchar_t caption[260]{};
 const int len=GetWindowTextW(hwnd,caption,260);
 if(len<=0)return TRUE;
 const auto bounds=toolbarLogicalRect(hwnd);
 if(bounds.width()<320 || bounds.height()<150)return TRUE;
 auto title=QString::fromWCharArray(caption,len).trimmed();
 if(title.isEmpty())return TRUE;
 // Use the full title for manual selection and recognize the SDR anywhere in it.
 if(title.contains(QRegularExpression(QStringLiteral(R"(\b(?:ae|æ)ther[\s_-]*sdr\b)"),
                     QRegularExpression::CaseInsensitiveOption)))
  title.prepend(QStringLiteral("AetherSDR · "));
 auto *out=reinterpret_cast<QList<DockWindow>*>(data);
 out->append(DockWindow{title,qint64(reinterpret_cast<quintptr>(hwnd)),bounds});
 return TRUE;
}
