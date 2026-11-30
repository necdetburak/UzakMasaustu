#include "Language.h"

#include <QCoreApplication>
#include <QLocale>
#include <QSettings>

namespace {
Language *s_instance = nullptr;
}

Language *Language::initialize(QQmlEngine *engine)
{
    Q_ASSERT(!s_instance);
    s_instance = new Language(engine);
    return s_instance;
}

Language *Language::create(QQmlEngine *, QJSEngine *)
{
    Q_ASSERT(s_instance);
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

Language::Language(QQmlEngine *engine)
    : QObject(engine)
    , m_engine(engine)
{
    QSettings settings;
    QString code = settings.value(QStringLiteral("language")).toString();
    if (code != QLatin1String("tr") && code != QLatin1String("en"))
        code = QLocale::system().language() == QLocale::Turkish ? QStringLiteral("tr") : QStringLiteral("en");
    m_current = code;
    apply();
}

void Language::setCurrent(const QString &code)
{
    if (code == m_current || (code != QLatin1String("tr") && code != QLatin1String("en")))
        return;
    m_current = code;
    QSettings().setValue(QStringLiteral("language"), code);
    apply();
    m_engine->retranslate();
    emit currentChanged();
}

void Language::apply()
{
    QCoreApplication::removeTranslator(&m_translator);
    if (m_current == QLatin1String("tr")) {
        if (m_translator.load(QStringLiteral(":/i18n/UzakMasaustu_tr.qm")))
            QCoreApplication::installTranslator(&m_translator);
        QLocale::setDefault(QLocale(QLocale::Turkish, QLocale::Turkey));
    } else {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    }
}
