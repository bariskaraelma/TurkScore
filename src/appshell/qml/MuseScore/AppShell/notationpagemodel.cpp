/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "notationpagemodel.h"

#include "internal/applicationuiactions.h"
#include "dockwindow/idockwindow.h"

#include "async/async.h"
#include "settings.h"

#include <QTimer>

#include "log.h"

using namespace mu::appshell;
using namespace mu::notation;
using namespace muse::actions;

// Makam: the same key as in MakamToolsModel and the Appearance preferences
static const muse::Settings::Key MAKAM_INTERFACE_KEY("makam", "makam/interface");

static bool isMakamFinaleInterface(const muse::Val& value)
{
    return value.toString() != "musescore";   // unset: Finale, the default
}

NotationPageModel::NotationPageModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

bool NotationPageModel::isNavigatorVisible() const
{
    return configuration()->isNotationNavigatorVisible();
}

bool NotationPageModel::isBraillePanelVisible() const
{
    return brailleConfiguration()->braillePanelEnabled();
}

void NotationPageModel::init()
{
    TRACEFUNC;

    if (m_inited) {
        return;
    }

    for (const ActionCode& actionCode : ApplicationUiActions::toggleDockActions().keys()) {
        DockName dockName = ApplicationUiActions::toggleDockActions()[actionCode];
        dispatcher()->reg(this, actionCode, [=]() { toggleDock(dockName); });
    }

    globalContext()->currentNotationChanged().onNotify(this, [this]() {
        onNotationChanged();
        scheduleUpdateDrumsetPanelVisibility();
        scheduleUpdatePercussionPanelVisibility();
    });

    extensionsProvider()->manifestListChanged().onNotify(this, [this]() {
        scheduleUpdateExtensionsToolBarVisibility();
    });

    extensionsProvider()->manifestChanged().onReceive(this, [this](const muse::extensions::Manifest&) {
        scheduleUpdateExtensionsToolBarVisibility();
    });

    brailleConfiguration()->braillePanelEnabledChanged().onNotify(this, [this]() {
        emit isBraillePanelVisibleChanged();
    });

    onNotationChanged();

    scheduleUpdateDrumsetPanelVisibility();
    scheduleUpdatePercussionPanelVisibility();
    scheduleUpdateExtensionsToolBarVisibility();

    notationSceneConfiguration()->useNewPercussionPanelChanged().onNotify(this, [this]() {
        scheduleUpdateDrumsetPanelVisibility();
        scheduleUpdatePercussionPanelVisibility();
    });

    notationSceneConfiguration()->percussionPanelAutoShowModeChanged().onNotify(this, [this]() {
        scheduleUpdatePercussionPanelVisibility();
    });

    // Makam: with the Finale-like interface the panels on the left are closed when the program starts
    // and when the interface is chosen (after the Preferences dialog, hence the timer); with the
    // MuseScore interface they are opened again when chosen, not at start (the user's layout)
    if (isMakamFinaleInterface(muse::settings()->value(MAKAM_INTERFACE_KEY))) {
        QTimer::singleShot(0, this, [this]() { applyMakamInterface(true); });
    }
    dispatcher()->reg(this, "makam-properties", this, &NotationPageModel::onMakamProperties);
    muse::settings()->valueChanged(MAKAM_INTERFACE_KEY).onReceive(this, [this](const muse::Val& value) {
        const bool finale = isMakamFinaleInterface(value);
        QTimer::singleShot(0, this, [this, finale]() { applyMakamInterface(finale); });
    });

    m_inited = true;
}

void NotationPageModel::applyMakamInterface(bool finale)
{
    muse::dock::IDockWindow* window = dockWindowProvider()->window();
    if (!window) {
        return;
    }

    // the whole left column (Palettes, Layout, Properties); Properties comes back as a floating
    // window (onMakamProperties); all come back docked when the MuseScore interface is chosen
    const bool open = !finale;
    for (const DockName& name : { PALETTES_PANEL_NAME, LAYOUT_PANEL_NAME, INSPECTOR_PANEL_NAME }) {
        if (window->isDockOpen(name) != open) {
            dispatcher()->dispatch("dock-set-open", ActionData::make_arg2<QString, bool>(name, open));
        }
    }
    if (!finale && window->isDockFloating(INSPECTOR_PANEL_NAME)) {
        window->toggleDockFloating(INSPECTOR_PANEL_NAME);
    }
}

void NotationPageModel::onMakamProperties(const ActionData& args)
{
    // args: true = only open it (Söz, Metin), false = open or close it (its button); a second
    // true = only close it (another tool button of the tool bar was clicked)
    const bool openOnly = args.count() > 0 && args.arg<bool>(0);
    const bool closeOnly = args.count() > 1 && args.arg<bool>(1);

    muse::dock::IDockWindow* window = dockWindowProvider()->window();
    if (!window) {
        return;
    }

    if (closeOnly) {
        if (window->isDockOpen(INSPECTOR_PANEL_NAME)) {
            window->setDockOpen(INSPECTOR_PANEL_NAME, false);
        }
        return;
    }

    if (window->isDockOpen(INSPECTOR_PANEL_NAME)) {
        if (!openOnly) {
            window->setDockOpen(INSPECTOR_PANEL_NAME, false);
        }
        return;
    }

    window->setDockOpen(INSPECTOR_PANEL_NAME, true);
    QTimer::singleShot(0, this, [this]() {
        muse::dock::IDockWindow* w = dockWindowProvider()->window();
        if (w && w->isDockOpen(INSPECTOR_PANEL_NAME) && !w->isDockFloating(INSPECTOR_PANEL_NAME)) {
            w->toggleDockFloating(INSPECTOR_PANEL_NAME);
        }
    });
}

QString NotationPageModel::notationToolBarName() const
{
    return NOTATION_TOOLBAR_NAME;
}

QString NotationPageModel::playbackToolBarName() const
{
    return PLAYBACK_TOOLBAR_NAME;
}

QString NotationPageModel::undoRedoToolBarName() const
{
    return UNDO_REDO_TOOLBAR_NAME;
}

QString NotationPageModel::noteInputBarName() const
{
    return NOTE_INPUT_BAR_NAME;
}

QString NotationPageModel::extensionsToolBarName() const
{
    return EXTENSIONS_TOOLBAR_NAME;
}

QString NotationPageModel::palettesPanelName() const
{
    return PALETTES_PANEL_NAME;
}

QString NotationPageModel::layoutPanelName() const
{
    return LAYOUT_PANEL_NAME;
}

QString NotationPageModel::inspectorPanelName() const
{
    return INSPECTOR_PANEL_NAME;
}

QString NotationPageModel::selectionFiltersPanelName() const
{
    return SELECTION_FILTERS_PANEL_NAME;
}

QString NotationPageModel::undoHistoryPanelName() const
{
    return UNDO_HISTORY_PANEL_NAME;
}

QString NotationPageModel::mixerPanelName() const
{
    return MIXER_PANEL_NAME;
}

QString NotationPageModel::pianoKeyboardPanelName() const
{
    return PIANO_KEYBOARD_PANEL_NAME;
}

QString NotationPageModel::timelinePanelName() const
{
    return TIMELINE_PANEL_NAME;
}

QString NotationPageModel::drumsetPanelName() const
{
    return DRUMSET_PANEL_NAME;
}

QString NotationPageModel::percussionPanelName() const
{
    return PERCUSSION_PANEL_NAME;
}

QString NotationPageModel::statusBarName() const
{
    return NOTATION_STATUSBAR_NAME;
}

void NotationPageModel::onNotationChanged()
{
    INotationPtr notation = globalContext()->currentNotation();
    if (!notation) {
        return;
    }

    INotationNoteInputPtr noteInput = notation->interaction()->noteInput();
    noteInput->stateChanged().onNotify(this, [this]() {
        scheduleUpdateDrumsetPanelVisibility();
        scheduleUpdatePercussionPanelVisibility();
    }, Asyncable::Mode::SetReplace /* FIXME */);

    INotationInteractionPtr notationInteraction = notation->interaction();
    notationInteraction->selectionChanged().onNotify(this, [this]() {
        scheduleUpdateDrumsetPanelVisibility();
        scheduleUpdatePercussionPanelVisibility();
    }, Asyncable::Mode::SetReplace /* FIXME */);
}

void NotationPageModel::toggleDock(const QString& name)
{
    if (name == NOTATION_NAVIGATOR_PANEL_NAME) {
        configuration()->setIsNotationNavigatorVisible(!isNavigatorVisible());
        emit isNavigatorVisibleChanged();
        return;
    }

    if (name == NOTATION_BRAILLE_PANEL_NAME) {
        brailleConfiguration()->setBraillePanelEnabled(!isBraillePanelVisible());
        emit isBraillePanelVisibleChanged();
        return;
    }

    dispatcher()->dispatch("dock-toggle", ActionData::make_arg1<QString>(name));
}

void NotationPageModel::scheduleUpdateDrumsetPanelVisibility()
{
    if (m_updateDrumsetPanelVisibilityScheduled) {
        return;
    }

    m_updateDrumsetPanelVisibilityScheduled = true;

    //! NOTE: ensure we don't update it multiple times in succession
    muse::async::Async::call(this, [this]() {
        doUpdateDrumsetPanelVisibility();
        m_updateDrumsetPanelVisibilityScheduled = false;
    });
}

void NotationPageModel::doUpdateDrumsetPanelVisibility()
{
    TRACEFUNC;

    const muse::dock::IDockWindow* window = dockWindowProvider()->window();
    if (!window) {
        return;
    }

    auto setDrumsetPanelOpen = [this, window](bool open) {
        if (open == window->isDockOpen(DRUMSET_PANEL_NAME)) {
            return;
        }

        dispatcher()->dispatch("dock-set-open", ActionData::make_arg2<QString, bool>(DRUMSET_PANEL_NAME, open));
    };

    // This should never be open when the new percussion panel is in use...
    if (notationSceneConfiguration()->useNewPercussionPanel()) {
        setDrumsetPanelOpen(false);
        return;
    }

    const INotationPtr notation = globalContext()->currentNotation();
    if (!notation) {
        setDrumsetPanelOpen(false);
        return;
    }

    const INotationNoteInputPtr noteInput = notation->interaction()->noteInput();
    const bool shouldOpen = noteInput->isNoteInputMode() && noteInput->state().drumset() != nullptr;

    setDrumsetPanelOpen(shouldOpen);
}

void NotationPageModel::scheduleUpdatePercussionPanelVisibility()
{
    if (m_updatePercussionPanelVisibilityScheduled) {
        return;
    }

    m_updatePercussionPanelVisibilityScheduled = true;

    //! NOTE: ensure we don't update it multiple times in succession
    muse::async::Async::call(this, [this]() {
        doUpdatePercussionPanelVisibility();
        m_updatePercussionPanelVisibilityScheduled = false;
    });
}

void NotationPageModel::doUpdatePercussionPanelVisibility()
{
    TRACEFUNC;

    //! NOTE: If the user is entering percussion notes with the piano keyboard, we can assume that they
    //! don't want the percussion panel to auto-show...
    const muse::dock::IDockWindow* window = dockWindowProvider()->window();
    if (!window || window->isDockOpen(PIANO_KEYBOARD_PANEL_NAME)) {
        return;
    }

    auto setPercussionPanelOpen = [this, window](bool open) {
        if (open == window->isDockOpen(PERCUSSION_PANEL_NAME)) {
            return;
        }

        dispatcher()->dispatch("dock-set-open", ActionData::make_arg2<QString, bool>(PERCUSSION_PANEL_NAME, open));
    };

    // This should never be open when the old drumset panel is in use...
    if (!notationSceneConfiguration()->useNewPercussionPanel()) {
        setPercussionPanelOpen(false);
        return;
    }

    const PercussionPanelAutoShowMode autoShowMode = notationSceneConfiguration()->percussionPanelAutoShowMode();
    const INotationPtr notation = globalContext()->currentNotation();
    if (!notation || !notation->elements() || autoShowMode == PercussionPanelAutoShowMode::NEVER) {
        return;
    }

    const INotationNoteInputPtr noteInput = notation->interaction()->noteInput();
    const bool autoClose = notationSceneConfiguration()->autoClosePercussionPanel();
    if (noteInput && !noteInput->isNoteInputMode() && autoShowMode == PercussionPanelAutoShowMode::UNPITCHED_STAFF_NOTE_INPUT) {
        if (autoClose) {
            setPercussionPanelOpen(false);
        }
        return;
    }

    const mu::engraving::Score* score = notation->elements()->msScore();
    const INotationSelectionPtr selection = notation->interaction()->selection();
    if (!score || !selection || selection->isNone()) {
        if (autoClose) {
            setPercussionPanelOpen(false);
        }
        return;
    }

    if (selection->isRange()) {
        const INotationSelectionRangePtr rangeSelection = selection->range();
        if (!rangeSelection) {
            if (autoClose) {
                setPercussionPanelOpen(false);
            }
            return;
        }
        for (const Part* p : rangeSelection->selectedParts()) {
            if (p->hasDrumStaff()) {
                continue;
            }
            if (autoClose) {
                setPercussionPanelOpen(false);
            }
            return;
        }
    } else {
        for (const EngravingItem* e : selection->elements()) {
            const Staff* staff = e->staff();
            if (staff && staff->isDrumStaff(e->tick())) {
                continue;
            }
            if (autoClose) {
                setPercussionPanelOpen(false);
            }
            return;
        }
    }

    setPercussionPanelOpen(true);
}

void NotationPageModel::scheduleUpdateExtensionsToolBarVisibility()
{
    if (m_updateExtensionsToolBarVisibilityScheduled) {
        return;
    }

    m_updateExtensionsToolBarVisibilityScheduled = true;

    //! NOTE: ensure we don't update it multiple times in succession
    muse::async::Async::call(this, [this]() {
        doUpdateExtensionsToolBarVisibility();
        m_updateExtensionsToolBarVisibilityScheduled = false;
    });
}

void NotationPageModel::doUpdateExtensionsToolBarVisibility()
{
    const muse::dock::IDockWindow* window = dockWindowProvider()->window();
    if (!window) {
        return;
    }

    auto setExtensionsToolBarOpen = [this, window](bool open) {
        if (open == window->isDockOpen(EXTENSIONS_TOOLBAR_NAME)) {
            return;
        }

        dispatcher()->dispatch("dock-set-open", ActionData::make_arg2<QString, bool>(EXTENSIONS_TOOLBAR_NAME, open));
    };

    muse::extensions::ManifestList enabledExtensions = extensionsProvider()->manifestList(muse::extensions::Filter::Enabled);
    for (const muse::extensions::Manifest& m : enabledExtensions) {
        for (const muse::extensions::Action& a : m.actions) {
            if (!a.showOnToolbar) {
                continue;
            }

            setExtensionsToolBarOpen(true);
            return;
        }
    }

    setExtensionsToolBarOpen(false);
}
