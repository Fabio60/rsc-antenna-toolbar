// Shortcut capture is local to this small modal dialog. The native registrations
// have already been released. No key is recorded outside this dialog.
class CaptureAntennaKey final : public QDialog {
 QLabel *feedback;
public:
 RouteChord value;
 CaptureAntennaKey(QWidget *parent,RouteSlot p):QDialog(parent){
  setWindowTitle(p.label());
  auto *lay=new QVBoxLayout(this);
  lay->addWidget(new QLabel("Press a function key, a numeric keypad key or a combination.",this));
  feedback=new QLabel("Esc cancels. Avoid keys used for logging, PTT or macros.",this);
  lay->addWidget(feedback);
  setMinimumWidth(420);
 }
protected:
 bool event(QEvent *e)override{
  if(e->type()==QEvent::ShortcutOverride){e->accept();return true;}
  return QDialog::event(e);
 }
 void keyPressEvent(QKeyEvent *e)override{
  e->accept();
  if(e->isAutoRepeat())return;
  const auto k=e->key();
  if(k==Qt::Key_Escape){reject();return;}
  if(k==Qt::Key_Shift||k==Qt::Key_Control||k==Qt::Key_Meta||k==Qt::Key_Alt)return;
  value=RouteChord::capture(*e);
  if(!value.valid()){
   feedback->setText("Try F1–F20, Num 0–9 or a modifier + letter or digit.");
   return;
  }
  accept();
 }
};

class RouteKeyEditor final : public QDialog {
 QTreeWidget *table;
 QLabel *note;
 QMap<QTreeWidgetItem*,RouteSlot> addresses;
 void refresh(){
  for(auto it=addresses.cbegin();it!=addresses.cend();++it)
   it.key()->setText(2,draft.contains(it.value())?draft.value(it.value()).display:QStringLiteral("—"));
 }
 void record(){
  auto *item=table->currentItem();
  if(!item)return;
  const RouteSlot pos=addresses.value(item);
  CaptureAntennaKey capture(this,pos);
  if(capture.exec()!=QDialog::Accepted)return;
  const auto other=duplicateKey(draft,pos,capture.value);
  if(!other.isEmpty()){
   note->setText("Already assigned to "+other+". Clear that assignment first.");
   return;
  }
  draft.insert(pos,capture.value);
  note->setText("Press Save to store changes. Click Keys on the toolbar to activate.");
  refresh();
 }
public:
 AntennaKeyMap draft;
 RouteKeyEditor(QWidget *parent,const QMap<RouteSlot,QString> &names,
                const AntennaKeyMap &keys,RouteSlot initial):QDialog(parent),draft(keys){
  setWindowTitle("Antenna hotkeys");
  resize(565,445);
  auto *layout=new QVBoxLayout(this);
  auto *help=new QLabel("The key follows the button position on every band and station, not the antenna name. "
                         "Global bindings take the key away from other apps while Keys is on.",this);
  help->setWordWrap(true);
  layout->addWidget(help);
  table=new QTreeWidget(this);
  table->setHeaderLabels({"Position","Antenna now","Global key"});
  table->setRootIsDecorated(false);
  table->setUniformRowHeights(true);
  table->setSelectionMode(QAbstractItemView::SingleSelection);
  table->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
  table->header()->setSectionResizeMode(1,QHeaderView::Stretch);
  table->setColumnWidth(2,155);
  layout->addWidget(table);
  // Snapshot strings only: a profile refresh may have deleted every original widget.
  auto entries=names;
  for(auto p:keys.keys())if(!entries.contains(p))entries.insert(p,QStringLiteral("—"));
  for(auto it=entries.cbegin();it!=entries.cend();++it){
   auto *item=new QTreeWidgetItem(table,QStringList{it.key().label(),it.value(),QString()});
   addresses.insert(item,it.key());
   if(it.key()==initial)table->setCurrentItem(item);
  }
  if(!table->currentItem() && table->topLevelItemCount())table->setCurrentItem(table->topLevelItem(0));
  if(auto *item=table->currentItem())table->scrollToItem(item);
  refresh();
  note=new QLabel("Double-click a row to record. A missing position does nothing.",this);
  note->setWordWrap(true);
  note->setStyleSheet("color:#ffc270;");
  layout->addWidget(note);
  auto *bar=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel,this);
  auto *assign=bar->addButton("Set key…",QDialogButtonBox::ActionRole);
  auto *clear=bar->addButton("Clear key",QDialogButtonBox::ActionRole);
  layout->addWidget(bar);
  connect(assign,&QPushButton::clicked,this,[this]{record();});
  connect(table,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem*,int){record();});
  connect(clear,&QPushButton::clicked,this,[this](){
   if(auto *i=table->currentItem()){draft.remove(addresses.value(i));refresh();note->setText("Save to confirm.");}
  });
  connect(bar,&QDialogButtonBox::accepted,this,&QDialog::accept);
  connect(bar,&QDialogButtonBox::rejected,this,&QDialog::reject);
 }
};
