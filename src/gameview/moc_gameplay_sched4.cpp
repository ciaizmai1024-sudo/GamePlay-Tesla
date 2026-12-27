// Qt Meta Object Compiler output (revision 63 / Qt 4.8.7 ABI) for GamePlayWaker4.
#include "gameplay_sched4.h"
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'gameplay_sched4.h' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 63
#error "Qt 4.8.7 headers required for revision 63 meta-object layout."
#endif

QT_BEGIN_MOC_NAMESPACE
static const uint qt_meta_data_GamePlayWaker4[] = {
       6,       // revision
       0,       // classname
       0,    0, // classinfo
       1,   14, // methods
       0,    0, // properties
       0,    0, // enums/sets
       0,    0, // constructors
       0,       // flags
       0,       // signalCount
      16,   15,   15,   15, 0x0a,
       0        // eod
};

static const char qt_meta_stringdata_GamePlayWaker4[] = {
    "GamePlayWaker4\0\0attempt()\0"
};

void GamePlayWaker4::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a) {
    if (_c == QMetaObject::InvokeMetaMethod) {
        Q_ASSERT(staticMetaObject.cast(_o));
        auto *_t = static_cast<GamePlayWaker4 *>(_o);
        switch (_id) {
        case 0: _t->attempt(); break;
        default: ;
        }
    }
    Q_UNUSED(_a);
}

const QMetaObjectExtraData GamePlayWaker4::staticMetaObjectExtraData = {
    0, qt_static_metacall
};

const QMetaObject GamePlayWaker4::staticMetaObject = {
    { &QObject::staticMetaObject, qt_meta_stringdata_GamePlayWaker4,
      qt_meta_data_GamePlayWaker4, &staticMetaObjectExtraData }
};

#ifdef Q_NO_DATA_RELOCATION
const QMetaObject &GamePlayWaker4::getStaticMetaObject() { return staticMetaObject; }
#endif

const QMetaObject *GamePlayWaker4::metaObject() const {
    return QObject::d_ptr->metaObject ? QObject::d_ptr->metaObject : &staticMetaObject;
}

void *GamePlayWaker4::qt_metacast(const char *_clname) {
    if (!_clname) return 0;
    if (!strcmp(_clname, qt_meta_stringdata_GamePlayWaker4))
        return static_cast<void *>(const_cast<GamePlayWaker4 *>(this));
    return QObject::qt_metacast(_clname);
}

int GamePlayWaker4::qt_metacall(QMetaObject::Call _c, int _id, void **_a) {
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0) return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 1) qt_static_metacall(this, _c, _id, _a);
        _id -= 1;
    }
    return _id;
}
QT_END_MOC_NAMESPACE
