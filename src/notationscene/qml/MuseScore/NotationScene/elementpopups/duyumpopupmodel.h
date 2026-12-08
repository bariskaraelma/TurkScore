/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TurkScore (MuseScore Studio fork for Turkish makam music)
 */
#pragma once

#include <QObject>

#include "../abstractelementpopupmodel.h"

namespace mu::notation {
// Makam: the small popup of a duyum mark (a fingering "+5", "−2", "0~−4"): its value in mandal
// from the natural, or the two values of a glide mark, as numbers only
class DuyumPopupModel : public AbstractElementPopupModel
{
    Q_OBJECT

    Q_PROPERTY(bool isGlide READ isGlide WRITE setIsGlide NOTIFY valuesChanged)
    Q_PROPERTY(int from READ from WRITE setFrom NOTIFY valuesChanged)
    Q_PROPERTY(int to READ to WRITE setTo NOTIFY valuesChanged)
    Q_PROPERTY(int maxValue READ maxValue CONSTANT)

    QML_ELEMENT

public:
    explicit DuyumPopupModel(QObject* parent = nullptr);

    Q_INVOKABLE void init() override;

    bool isGlide() const;
    int from() const;
    int to() const;
    int maxValue() const;

public slots:
    void setIsGlide(bool glide);
    void setFrom(int value);
    void setTo(int value);

signals:
    void valuesChanged();

private:
    void write(int from, std::optional<int> to);
};
}
