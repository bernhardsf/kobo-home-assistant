#pragma once
#include <QPushButton>
#include <QTouchEvent>

namespace Trial {
// Welcome consumes touch events itself. Accept a single finger here so Qt
// does not route the trial tap to that parent or synthesize a second click.
class TrialButton final : public QPushButton {
    bool held=false;
public:
    explicit TrialButton(QWidget *parent):QPushButton("Try v2",parent){
        setObjectName("vineaTrial");
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_AcceptTouchEvents);
        setGeometry(parent->width()-263,parent->height()*13/100,195,96);
        setStyleSheet("QPushButton{background:white;color:black;border:3px solid black;font-size:34px;}");
    }
    bool event(QEvent *event) override{
        switch(event->type()){
        case QEvent::TouchBegin:case QEvent::TouchUpdate:case QEvent::TouchEnd:{
            auto t=static_cast<QTouchEvent*>(event);
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
            auto points=t->points();
            bool inside=points.size()==1 && rect().contains(points.first().position().toPoint());
#else
            auto points=t->touchPoints();
            bool inside=points.size()==1 && rect().contains(points.first().pos().toPoint());
#endif
            held=inside && (held || event->type()==QEvent::TouchBegin);
            event->accept();
            if(event->type()==QEvent::TouchEnd && held){
                held=false;
                click();
            }
            return true;
        }
        case QEvent::TouchCancel:held=false;event->accept();return true;
        case QEvent::Hide:case QEvent::WindowDeactivate:held=false;break;
        default:break;
        }
        return QPushButton::event(event);
    }
};
}
