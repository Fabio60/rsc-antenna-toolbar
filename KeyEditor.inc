// Shortcut capture is local to this small modal dialog. The native registrations
// have already been released. No key is recorded outside this dialog.
class CaptureAntennaKey final : public QDialog {
 QLabel *feedback;
 QToolButton *ctrlBox,*shiftBox;
 Qt::KeyboardModifiers held=Qt::NoModifier;
 Qt::KeyboardModifiers picked()const{
  Qt::KeyboardModifiers flags;
  if(ctrlBox->isChecked())flags|=RouteChord::physicalCtrl();
  if(shiftBox->isChecked())flags|=Qt::ShiftModifier;
  return flags;
 }
 void preview(){
  const auto flags=RouteChord::bits(held|picked());
  feedback->setText(flags<0?QStringLiteral("Reserved modifier. Try Ctrl or Shift."):
                    flags?RouteChord::prefix(flags)+QStringLiteral("…   Press the final key"):
                          QStringLiteral("Waiting for a key…"));
 }
public:
 RouteChord value;
 CaptureAntennaKey(QWidget *parent,RouteSlot p):QDialog(parent){
  setWindowTitle(p.label());
  auto *lay=new QVBoxLayout(this);
  lay->addWidget(new QLabel("Hold or click Ctrl / Shift, then press a letter, digit, F-key or keypad key.",this));
  auto *line=new QHBoxLayout;
  lay->addLayout(line);
  auto toggle=[&](const QString &name){
   auto *b=new QToolButton(this);
   b->setText(name);b->setFocusPolicy(Qt::NoFocus);b->setCheckable(true);
   b->setMinimumSize(76,30);
   b->setStyleSheet("QToolButton:checked{background:#186044;color:#ccffe1;}");
   line->addWidget(b);
   connect(b,&QToolButton::toggled,this,[this]{preview();});
   return b;
  };
  ctrlBox=toggle("Ctrl");shiftBox=toggle("Shift");
  feedback=new QLabel(this);
  feedback->setObjectName("comboPreview");
  feedback->setStyleSheet("font-weight:bold;");
  line->addWidget(feedback,1);
  lay->addWidget(new QLabel("Esc cancels. Avoid keys used for PTT, logging or macros.",this));
  setMinimumWidth(440);preview();
 }
protected:
 bool event(QEvent *e)override{
  if(e->type()==QEvent::ShortcutOverride){e->accept();return true;}
  if(e->type()==QEvent::WindowDeactivate){held=Qt::NoModifier;preview();}
  return QDialog::event(e);
 }
 void keyReleaseEvent(QKeyEvent *e)override{
  e->accept();
  if(e->isAutoRepeat())return;
  const auto part=RouteChord::modifierKey(e->key());
  if(part!=Qt::NoModifier){held.setFlag(part,false);preview();}
 }
 void keyPressEvent(QKeyEvent *e)override{
  e->accept();
  if(e->isAutoRepeat())return;
  if(e->key()==Qt::Key_Escape){reject();return;}
  const auto part=RouteChord::modifierKey(e->key());
  if(part!=Qt::NoModifier){
   held|=part;preview();return;
  }
  // Held is preview-only. A missing release must not make a plain
  // letter a shortcut. Only the key event and explicit toggles count.
  value=RouteChord::capture(*e,picked());
  if(!value.valid()){
   feedback->setText("Try Ctrl+1, Shift+2, F9 or Num 1.");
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
  if(capture.value.modifiers==4)
   note->setText("Shift: this shortcut also applies while typing. Avoid keys used by your logger.");
  else note->setText("Press Save to store changes. Click Keys on the toolbar to activate.");
  refresh();
 }
public:
 AntennaKeyMap draft;
 RouteKeyEditor(QWidget *parent,const QMap<RouteSlot,QString> &names,
                const AntennaKeyMap &keys,RouteSlot initial):QDialog(parent),draft(keys){
  setWindowTitle("Antenna hotkeys");
  resize(565,445);
  auto *layout=new QVBoxLayout(this);
  auto *help=new QLabel("Keys follow the button position on every band of this station only. "
                         "Use different keys for simultaneous stations. Keys reserves them system-wide.",this);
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
