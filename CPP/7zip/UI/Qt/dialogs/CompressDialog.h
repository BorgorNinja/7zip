#pragma once

#include "core/CoreTypes.h"
#include "core/SettingsService.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace SevenZip {
namespace UI {

/// Add to Archive dialog matching upstream CPP/7zip/UI/GUI/CompressDialog and CompressOptionsDialog.
class CompressDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CompressDialog(QWidget *parent = nullptr);
    ~CompressDialog() override = default;

    void setOptions(const Core::CompressOptions &options);
    Core::CompressOptions options() const { return m_options; }

    void setSingleFileMode(bool singleFile, const QString &originalFileName = QString());
    void setFormats(const QList<Core::ArchiveFormatInfo> &formats);

private slots:
    void onBrowseArchive();
    void onArchiveTextActivated(int index);
    void onArchiveEdited(const QString &text);
    void onFormatChanged(int index);
    void onLevelChanged(int index);
    void onMethodChanged(int index);
    void onDictionaryChanged(int index);
    void onOrderChanged(int index);
    void onSolidChanged(int index);
    void onThreadsChanged(int index);
    void onMemUseChanged(int index);
    void onSfxToggled(bool checked);
    void onShowPasswordToggled(bool checked);
    void onOptionsButtonClicked();
    void onHelp();
    void onAccepted();

private:
    friend class CompressOptionsDialog;

    void initFormatsAndCodecs();
    void populateFormatCombo();
    bool setArcPathFields(const QString &path, QString &outName, bool always);
    QString finalArchivePath() const;

    void formatChanged(bool isUserChange);
    void populateLevels();
    void populateMethods(int keepMethodId = -1);
    void methodChanged();
    void populateDictionaries();
    void populateOrders();
    void populateSolidSizes();
    void populateThreads();
    void populateMemUse();
    void populateEncryptionMethods();
    void updateSfxControls();
    void updateMemoryUsageDisplay();
    void updateOptionsSummary();
    void saveFormatOptionsInMemory();

    void setArchiveNameForFormat(bool prevWasSfx);
    void setArchiveName(const QString &name);
    void checkSfxNameChange();
    void syncFormatFromPath(const QString &path);

    int currentFormatIndex() const;
    Core::ArchiveFormatInfo currentFormatInfo() const;
    int currentStaticFormatIndex() const;
    int currentMethodIdRaw() const;
    int currentMethodId() const;
    QString currentMethodSpec(QString *estimatedNameOut = nullptr) const;
    bool isCurrentMethodEqualTo(const QString &methodName) const;
    QString currentEncryptionMethodSpec() const;
    int currentLevel() const;
    quint64 currentDictSpec() const;
    quint64 currentDictEffective() const;
    quint32 currentOrderSpec() const;
    bool currentOrderMode() const;
    quint32 currentSolidLogSpec() const;
    quint32 currentNumThreadsSpec() const;
    quint32 currentNumThreadsEffective() const;
    QString currentMemUseSpec() const;
    quint64 currentMemUseLimitBytes() const;

    bool estimateMemory(quint32 threads, quint64 dictBytes, quint64 &outCompressMem, quint64 &outDecompressMem) const;
    Core::CompressFormatSettings &ensureFormatSettings(const QString &formatName);
    const Core::CompressFormatSettings *findFormatSettings(const QString &formatName) const;

    Core::CompressOptions m_options;
    Core::CompressSettings m_settings;
    QList<Core::ArchiveFormatInfo> m_formats;
    QStringList m_externalMethods;

    bool m_singleFileMode = false;
    bool m_keepName = true;
    QString m_originalFileName;
    QString m_dirPrefix;
    QString m_startDirPrefix;
    int m_prevFormatIdx = -1;

    quint64 m_ramSize = 0;
    quint64 m_ramSizeReduced = 0;
    quint64 m_ramUsageAuto = 0;
    bool m_ramDefined = false;

    int m_autoMethodId = -1;
    quint64 m_autoDict = static_cast<quint64>(-1);
    quint32 m_autoOrder = 1;
    quint64 m_autoSolid = (1ULL << 20);
    quint32 m_autoThreads = 1;
    int m_defaultEncryptIdx = -1;
    QStringList m_memUseSpecs;
    bool m_updatingUi = false;

    // UI controls
    QLabel *m_dirPrefixLabel = nullptr;
    QComboBox *m_archiveCombo = nullptr;
    QPushButton *m_browseArchiveBtn = nullptr;

    QComboBox *m_formatCombo = nullptr;
    QComboBox *m_levelCombo = nullptr;
    QComboBox *m_methodCombo = nullptr;
    QComboBox *m_dictCombo = nullptr;
    QComboBox *m_orderCombo = nullptr;
    QComboBox *m_solidCombo = nullptr;
    QComboBox *m_threadsCombo = nullptr;
    QLabel *m_hwThreadsLabel = nullptr;
    QComboBox *m_memUseCombo = nullptr;
    QLabel *m_compMemLabel = nullptr;
    QLabel *m_decompMemLabel = nullptr;
    QComboBox *m_volumeCombo = nullptr;
    QLineEdit *m_paramsEdit = nullptr;
    QPushButton *m_optionsBtn = nullptr;
    QLabel *m_optionsSummaryLabel = nullptr;

    QComboBox *m_updateModeCombo = nullptr;
    QComboBox *m_pathModeCombo = nullptr;
    QCheckBox *m_sfxCheck = nullptr;
    QCheckBox *m_sharedCheck = nullptr;
    QCheckBox *m_deleteAfterCheck = nullptr;

    QGroupBox *m_encryptGroup = nullptr;
    QLineEdit *m_password1Edit = nullptr;
    QLabel *m_password2Label = nullptr;
    QLineEdit *m_password2Edit = nullptr;
    QCheckBox *m_showPasswordCheck = nullptr;
    QLabel *m_encryptMethodLabel = nullptr;
    QComboBox *m_encryptMethodCombo = nullptr;
    QCheckBox *m_encryptNamesCheck = nullptr;
};

} // namespace UI
} // namespace SevenZip
