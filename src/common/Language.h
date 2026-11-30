#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QTranslator>

// UI language switching (Turkish / English). Source strings are English.
class Language : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY currentChanged)
public:
    // Must be called once before the QML engine loads.
    static Language *initialize(QQmlEngine *engine);
    static Language *create(QQmlEngine *, QJSEngine *);

    QString current() const { return m_current; }
    void setCurrent(const QString &code);

signals:
    void currentChanged();

private:
    explicit Language(QQmlEngine *engine);
    void apply();

    QQmlEngine *m_engine;
    QTranslator m_translator;
    QString m_current;
};
