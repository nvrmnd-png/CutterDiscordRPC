#include "OptionsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

OptionsDialog::OptionsDialog(const Config &config, const QString &status, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Discord Rich Presence"));
    setModal(true);

    m_enabled = new QCheckBox(QStringLiteral("Enabled"));
    m_filename = new QCheckBox(QStringLiteral("Show file name"));
    m_function = new QCheckBox(QStringLiteral("Show function"));
    m_address = new QCheckBox(QStringLiteral("Show address"));
    m_elapsed = new QCheckBox(QStringLiteral("Show elapsed time"));
    m_architecture = new QCheckBox(QStringLiteral("Show architecture"));

    m_enabled->setChecked(config.enabled);
    m_filename->setChecked(config.showFilename);
    m_function->setChecked(config.showFunction);
    m_address->setChecked(config.showAddress);
    m_elapsed->setChecked(config.showTime);
    m_architecture->setChecked(config.showArch);

    m_filename->setToolTip(
            QStringLiteral("Everyone on your friends list can read the file name. Turn this off "
                           "for confidential work."));

    m_addressType = new QComboBox;
    m_addressType->addItem(QStringLiteral("Cursor"), static_cast<int>(AddressType::Cursor));
    m_addressType->addItem(QStringLiteral("Function start"),
                           static_cast<int>(AddressType::FunctionStart));
    m_addressType->setCurrentIndex(m_addressType->findData(static_cast<int>(config.addressType)));

    m_updateInterval = new QSpinBox;
    m_updateInterval->setRange(Config::kMinUpdateInterval, Config::kMaxUpdateInterval);
    m_updateInterval->setSuffix(QStringLiteral(" s"));
    m_updateInterval->setValue(config.updateInterval);

    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Address"), m_addressType);
    form->addRow(QStringLiteral("Interval"), m_updateInterval);

    m_status = new QLabel(status);
    m_status->setEnabled(false);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_enabled);
    layout->addWidget(m_filename);
    layout->addWidget(m_function);
    layout->addWidget(m_address);
    layout->addWidget(m_elapsed);
    layout->addWidget(m_architecture);
    layout->addLayout(form);
    layout->addWidget(m_status);
    layout->addWidget(buttons);
    layout->setSizeConstraint(QLayout::SetFixedSize);
}

void OptionsDialog::setStatus(const QString &status)
{
    m_status->setText(status);
}

Config OptionsDialog::result() const
{
    Config config;
    config.enabled = m_enabled->isChecked();
    config.showFilename = m_filename->isChecked();
    config.showFunction = m_function->isChecked();
    config.showAddress = m_address->isChecked();
    config.showTime = m_elapsed->isChecked();
    config.showArch = m_architecture->isChecked();
    config.addressType = static_cast<AddressType>(m_addressType->currentData().toInt());
    config.updateInterval = m_updateInterval->value();
    return config;
}
