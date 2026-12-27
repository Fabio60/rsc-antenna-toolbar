#include <QtWidgets>
#include <array>
class Toolbar : public QWidget {
 std::array<QWidget*,2> panels{};
 QSettings settings{"RSC","AntennaToolbar"};
public:
 Toolbar(){
 setWindowTitle("RSC Antenna Toolbar — DEMO"); setMinimumWidth(800);
 auto *root=new QVBoxLayout(this); root->setContentsMargins(5,3,5,3); root->setSpacing(3);
 auto *top=new QHBoxLayout; root->addLayout(top); top->addWidget(new QLabel("RSC"));
 auto *station=new QComboBox; station->addItems({"STN 1","STN 2","STN 3"}); top->addWidget(station); top->addStretch();
 auto *demo=new QLabel("● DEMO / OFFLINE"); demo->setStyleSheet("color:#d5b66d"); top->addWidget(demo);
 auto *pin=new QPushButton("Pin"); pin->setCheckable(true); top->addWidget(pin);
 connect(pin,&QPushButton::toggled,this,[this](bool b){setWindowFlag(Qt::WindowStaysOnTopHint,b);show();});
 auto *single=new QPushButton("1 Radio"); single->setCheckable(true); top->addWidget(single);
 auto *row=new QHBoxLayout; root->addLayout(row); row->setSpacing(5);
 for(int r=0;r<2;r++){
 auto *p=new QFrame; panels[r]=p; p->setObjectName("panel"); row->addWidget(p,1);
 auto *v=new QVBoxLayout(p);v->setContentsMargins(4,2,4,2);v->setSpacing(2);
 auto *head=new QHBoxLayout;v->addLayout(head);auto *slice=new QLabel(r?" B ":" A ");slice->setStyleSheet(r?"background:#9b7730;color:white":"background:#247eac;color:white");head->addWidget(slice);
 head->addWidget(new QLabel(r?"21.250.000  USB":"14.195.000  USB"));head->addStretch();
 auto *lock=new QPushButton("LOCK");lock->setCheckable(true);head->addWidget(lock);auto *ptt=new QPushButton("PTT TEST");ptt->setCheckable(true);head->addWidget(ptt);
 auto *status=new QLabel("READY");head->addWidget(status);
 auto *routes=new QWidget;v->addWidget(routes);auto *g=new QGridLayout(routes);g->setContentsMargins(0,0,0,0);g->setSpacing(2);
 for(int j=0;j<2;j++){g->addWidget(new QLabel(j?"RX":"TX"),j,0);auto *group=new QButtonGroup(routes);group->setExclusive(true);QStringList names=j?QStringList{"TX","EU","NA","SA","BVG"}:QStringList{"EU","NA","SA","AS","VERT"};for(int i=0;i<names.size();i++){auto *b=new QPushButton(names[i]);b->setCheckable(true);group->addButton(b,i);g->addWidget(b,j,i+1);b->setChecked(i==(j?0:r));if(!j&&i==3)b->setEnabled(false);}connect(station,&QComboBox::currentIndexChanged,group,[group,r,j](int){group->button(j?0:r)->setChecked(true);});}
 auto refresh=[=](){routes->setEnabled(!lock->isChecked()&&!ptt->isChecked());status->setText(ptt->isChecked()?"INHIBIT":lock->isChecked()?"LOCKED":"READY");};connect(lock,&QPushButton::toggled,p,refresh);connect(ptt,&QPushButton::toggled,p,refresh);connect(station,&QComboBox::currentIndexChanged,p,[=](int){lock->setChecked(false);ptt->setChecked(false);});
 }
 connect(single,&QPushButton::toggled,this,[this](bool b){panels[1]->setVisible(!b);});
 setStyleSheet("QWidget{background:#202327;color:#dce1e6;font-size:11px;} QFrame#panel{background:#191c20;border:1px solid #41464c;border-radius:3px;} QPushButton,QComboBox{background:#30353b;border:1px solid #484e55;border-radius:3px;padding:2px 6px;min-height:14px;} QPushButton:checked{background:#226b98;border-color:#429ac7;} QPushButton:disabled{color:#666b70;} QLabel{background:transparent;}");
 resize(1050,100);restoreGeometry(settings.value("geometry").toByteArray());
 }
 void closeEvent(QCloseEvent *e) override{settings.setValue("geometry",saveGeometry());QWidget::closeEvent(e);}
};
int main(int argc,char **argv){QApplication app(argc,argv);Toolbar w;w.show();return app.exec();}
