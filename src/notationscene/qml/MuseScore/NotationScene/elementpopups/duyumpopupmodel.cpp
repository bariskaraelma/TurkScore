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
    return mu::engraving::makam::DUYUM_MAX;
}

void DuyumPopupModel::setIsGlide(bool glide)
{
    if (glide == isGlide()) {
        return;
    }
    // a glide starts where the mark is and ends there too, until its end is changed
    write(from(), glide ? std::optional<int>(from()) : std::nullopt);
}

void DuyumPopupModel::setFrom(int value)
{
    write(value, isGlide() ? std::optional<int>(to()) : std::nullopt);
}

void DuyumPopupModel::setTo(int value)
{
    if (!isGlide()) {
        return;
    }
    write(from(), value);
}

void DuyumPopupModel::write(int from, std::optional<int> to)
{
    if (!m_item || !mu::engraving::makam::duyumMark(m_item)) {
        return;
    }

    beginCommand(muse::TranslatableString("undoableAction", "Edit duyum"));
    mu::engraving::makam::setDuyumMark(m_item, mu::engraving::makam::DuyumMark { from, to });
    endCommand();
    updateNotation();
    updateItemRect();
    emit valuesChanged();
}
}
