#pragma once

#include "Config.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QSpinBox;

class OptionsDialog : public QDialog
{
    Q_OBJECT

public:
    OptionsDialog(const Config &config, const QString &status, QWidget *parent = nullptr);

    Config result() const;

public slots:
    void setStatus(const QString &status);

private:
    QLabel *m_status = nullptr;
    QCheckBox *m_enabled = nullptr;
    QCheckBox *m_filename = nullptr;
    QCheckBox *m_function = nullptr;
    QCheckBox *m_address = nullptr;
    QCheckBox *m_elapsed = nullptr;
    QCheckBox *m_architecture = nullptr;
    QComboBox *m_addressType = nullptr;
    QSpinBox *m_updateInterval = nullptr;
};
