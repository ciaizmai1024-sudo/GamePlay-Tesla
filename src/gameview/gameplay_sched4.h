#ifndef GPT_SCHED4_H
#define GPT_SCHED4_H
#include <QObject>

class GamePlayWaker4 : public QObject {
    Q_OBJECT
public:
    explicit GamePlayWaker4(QObject *parent = 0) : QObject(parent) {}
public slots:
    void attempt();
};

#endif
