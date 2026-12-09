/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TurkScore (MuseScore Studio fork for Turkish makam music)
 */
#include "duyumpopupmodel.h"

#include "engraving/editing/makamtuner.h"

namespace mu::notation {
DuyumPopupModel::DuyumPopupModel(QObject* parent)
    : AbstractElementPopupModel(PopupModelType::TYPE_DUYUM, parent)
{
}

void DuyumPopupModel::init()
{
    AbstractElementPopupModel::init();

    // the mark changed (here, by ↑/↓, or by undo): show its values again
    connect(this, &AbstractElementPopupModel::dataChanged, this, &DuyumPopupModel::valuesChanged);
    emit valuesChanged();
}

bool DuyumPopupModel::isGlide() const
{
    const auto mark = mu::engraving::makam::duyumMark(m_item);
    return mark && mark->to.has_value();
}

int DuyumPopupModel::from() const
{
    const auto mark = mu::engraving::makam::duyumMark(m_item);
    return mark ? mark->from : 0;
}

int DuyumPopupModel::to() const
{
    const auto mark = mu::engraving::makam::duyumMark(m_item);
    return mark && mark->to ? *mark->to : from();
}

int DuyumPopupModel::maxValue() const
{
    return cents() ? mu::engraving::makam::DUYUM_MAX_CENTS : mu::engraving::makam::DUYUM_MAX;
}

bool DuyumPopupModel::cents() const
{
    const auto mark = mu::engraving::makam::duyumMark(m_item);
    return mark && mark->cents;
}

void DuyumPopupModel::setCents(bool cents)
{
    const auto mark = mu::engraving::makam::duyumMark(m_item);
    if (!mark || mark->cents == cents) {
        return;
    }
    // mandal to cents exactly (4 → 67¢), cents to the nearest mandal (50¢ → 3)
    const mu::engraving::makam::DuyumMark converted = mu::engraving::makam::convertDuyum(*mark, cents);
    write(converted.from, converted.to, cents);
}

void DuyumPopupModel::setIsGlide(bool glide)
{
    if (glide == isGlide()) {
        return;
    }
    // a glide starts where the mark is and ends there too, until its end is changed
    write(from(), glide ? std::optional<int>(from()) : std::nullopt, cents());
}

void DuyumPopupModel::setFrom(int value)
{
    write(value, isGlide() ? std::optional<int>(to()) : std::nullopt, cents());
}

void DuyumPopupModel::setTo(int value)
{
    if (!isGlide()) {
        return;
    }
    write(from(), value, cents());
}

void DuyumPopupModel::write(int from, std::optional<int> to, bool cents)
{
    if (!m_item || !mu::engraving::makam::duyumMark(m_item)) {
        return;
    }

    beginCommand(muse::TranslatableString("undoableAction", "Edit duyum"));
    mu::engraving::makam::setDuyumMark(m_item, mu::engraving::makam::DuyumMark { from, to, cents });
    endCommand();
    updateNotation();
    updateItemRect();
    emit valuesChanged();
}
}
