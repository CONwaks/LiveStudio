/******************************************************************************
    LiveStudio
    Copyright (C) 2026 ConsoftRix Ltd

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#include "PresenterPanel.hpp"
#include "Account.hpp"
#include "AlertsPage.hpp"
#include "AssistantPage.hpp"
#include "AlertStage.hpp"
#include "BiblePage.hpp"
#include "ExcerptsPage.hpp"
#include "ListenPage.hpp"
#include "LiveEngine.hpp"
#include "Presenter.hpp"
#include "ScriptureSource.hpp"
#include "SettingsWindow.hpp"
#include "SlidesPage.hpp"
#include "SongsPage.hpp"
#include "TimerPage.hpp"
#include "TimerStage.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyleHints>
#include <QToolButton>
#include <QVBoxLayout>

#include "moc_PresenterPanel.cpp"

namespace Live {

static constexpr const char *kDarkTheme = "com.livestudio.Dark";
static constexpr const char *kLightTheme = "com.livestudio.Light";

QString AppearanceMode()
{
	const char *mode = config_get_string(App()->GetUserConfig(), "LiveStudio", "Appearance");
	return mode && *mode ? QString(mode) : QString("dark");
}

void SetAppearanceMode(const QString &mode)
{
	config_t *config = App()->GetUserConfig();
	const bool dark = mode == "system" ? qApp->styleHints()->colorScheme() != Qt::ColorScheme::Light : mode != "light";
	const char *theme = dark ? kDarkTheme : kLightTheme;
	config_set_string(config, "LiveStudio", "Appearance", mode.toUtf8().constData());
	config_set_string(config, "Appearance", "Theme", theme);
	if (!App()->GetTheme() || App()->GetTheme()->id != theme) {
		App()->SetTheme(theme);
	}
}

void FillAppearanceMenu(QMenu *menu)
{
	QObject::connect(menu, &QMenu::aboutToShow, menu, [menu] {
		menu->clear();
		const std::pair<const char *, QString> modes[] = {{"light", PresenterPanel::tr("Light")},
								  {"dark", PresenterPanel::tr("Dark")},
#ifdef _WIN32
								  {"system", PresenterPanel::tr("Same as Windows")}};
#else
								  {"system", PresenterPanel::tr("Same as the system")}};
#endif
		for (const auto &entry : modes) {
			const QString id = entry.first;
			QAction *action = menu->addAction(entry.second);
			action->setCheckable(true);
			action->setChecked(AppearanceMode() == id);
			QObject::connect(action, &QAction::triggered, menu, [menu, id] {
				/* After the menu has closed: this restyles it. */
				QMetaObject::invokeMethod(
					menu, [id] { SetAppearanceMode(id); }, Qt::QueuedConnection);
			});
		}
	});
}

PresenterPanel::PresenterPanel(Engine *engine_, Presenter *presenter_, QWidget *parent)
	: QWidget(parent),
	  engine(engine_),
	  presenter(presenter_)
{
	setObjectName("livePresenter");
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	desk = new QWidget();
	locked = LockedPage();
	outer->addWidget(desk);
	outer->addWidget(locked);
	auto *layout = new QVBoxLayout(desk);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(8);

	/* Ready and on air */
	auto *monitors = new QGridLayout();
	monitors->setHorizontalSpacing(8);
	monitors->setVerticalSpacing(3);
	auto heading = [](const QString &text) {
		auto *label = new QLabel(text);
		label->setProperty("class", "text-title");
		return label;
	};
	ready = new MonitorView(MonitorView::Role::Ready);
	onAir = new MonitorView(MonitorView::Role::OnAir);
	ready->setToolTip(tr("Double-click to show it"));
	readyLabel = new QLabel();
	onAirLabel = new QLabel();
	for (QLabel *label : {readyLabel, onAirLabel}) {
		label->setTextFormat(Qt::PlainText);
		label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	}
	auto *airHeader = new QHBoxLayout();
	airHeader->addWidget(heading(tr("On air")), 1);
	auto *settings = new GlyphButton(Glyph::Settings, tr("Settings for scripture, themes, songs and listening"));
	settings->setObjectName("liveTitleButton");
	settings->setFixedSize(28, 24);
	connect(settings, &QToolButton::clicked, this, [this] { SettingsWindow::Open(this); });
	airHeader->addWidget(settings);
	monitors->addWidget(heading(tr("Ready")), 0, 0);
	monitors->addLayout(airHeader, 0, 1);
	monitors->addWidget(ready, 1, 0);
	monitors->addWidget(onAir, 1, 1);
	monitors->addWidget(readyLabel, 2, 0);
	monitors->addWidget(onAirLabel, 2, 1);
	monitors->setColumnStretch(0, 1);
	monitors->setColumnStretch(1, 1);
	layout->addLayout(monitors);

	auto *controls = new QHBoxLayout();
	auto *previous = new QPushButton("◀");
	previous->setToolTip(tr("Previous verse or slide"));
	previous->setAccessibleName(previous->toolTip());
	show = new QPushButton(tr("Show"));
	show->setObjectName("livePrimary");
	clear = new QPushButton(tr("Clear"));
	clear->setObjectName("liveClear");
	auto *next = new QPushButton("▶");
	next->setToolTip(tr("Next verse or slide"));
	next->setAccessibleName(next->toolTip());
	previous->setFixedWidth(44);
	next->setFixedWidth(44);
	controls->addWidget(previous);
	controls->addWidget(show, 2);
	controls->addWidget(clear, 2);
	controls->addWidget(next);
	layout->addLayout(controls);

	auto *routing = new QHBoxLayout();
	auto *route = new QComboBox();
	route->setAccessibleName(tr("Where it is shown"));
	route->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	route->setMinimumContentsLength(10);
	for (int i = 0; i < kOverlayCount; i++) {
		route->addItem(tr("Over program, overlay %1").arg(i + 1), i);
	}
	route->addItem(tr("Only in scenes that use it"), -1);
	route->setCurrentIndex(route->findData(presenter->Route()));
	auto *screens = new QPushButton(tr("Screens"));
	screens->setToolTip(tr("Choose which outputs show it"));
	auto *screenMenu = new QMenu(screens);
	connect(screenMenu, &QMenu::aboutToShow, this, [this, screenMenu] {
		screenMenu->clear();
		if (presenter->Route() >= 0) {
			AddDestinations(screenMenu, engine, presenter->Route());
		}
	});
	screens->setMenu(screenMenu);
	auto *add = new QPushButton(tr("Add to scene"));
	auto *addMenu = new QMenu(add);
	addMenu->addAction(tr("Scripture, songs and slides"), this,
			   [this] { emit AddToScene(kScriptureSourceId, "Live Scripture"); });
	addMenu->addAction(tr("Timer"), this, [this] { emit AddToScene(kTimerSourceId, "Live Timer"); });
	addMenu->addAction(tr("Scrolling alerts"), this, [this] { emit AddToScene(kAlertSourceId, "Live Alerts"); });
	add->setMenu(addMenu);
	routing->addWidget(route, 1);
	routing->addWidget(screens);
	routing->addWidget(add);
	layout->addLayout(routing);

	/* Pages */
	auto *body = new QHBoxLayout();
	body->setSpacing(8);
	auto *column = new QVBoxLayout();
	column->setSpacing(1);
	auto *pages = new QStackedWidget();
	bible = new BiblePage(presenter);
	songs = new SongsPage(presenter);
	listen = new ListenPage(presenter, bible, songs);
	auto *excerpts = new ExcerptsPage(presenter);
	connect(listen, &ListenPage::Excerpt, excerpts, &ExcerptsPage::Add);
	auto *slides = new SlidesPage(presenter);
	auto *alerts = new AlertsPage(engine, presenter);
	auto *assistant = new AssistantPage(presenter, bible, listen);
	auto addPage = [&](Glyph icon, const QString &name, QWidget *page) {
		auto *button = new RailButton(icon, name);
		/* Scrolls instead of squashing when the window is low. */
		auto *scroll = new PageArea(page);
		const int index = pages->addWidget(scroll);
		connect(button, &QAbstractButton::clicked, pages, [pages, index] {
			pages->setCurrentIndex(index);
			config_set_int(App()->GetUserConfig(), "LiveStudio", "Page", index);
		});
		column->addWidget(button);
		rail << button;
		return button;
	};
	RailButton *listenButton = addPage(Glyph::Listen, tr("Listen"), listen);
	QList<RailButton *> buttons{listenButton, addPage(Glyph::Bible, tr("Bible"), bible),
				    addPage(Glyph::Songs, tr("Songs"), songs),
				    addPage(Glyph::Slides, tr("Slides"), slides),
				    addPage(Glyph::Excerpts, tr("Excerpts"), excerpts),
				    addPage(Glyph::Timer, tr("Timer"), new TimerPage(engine, presenter)),
				    addPage(Glyph::Alerts, tr("Alerts"), alerts),
				    addPage(Glyph::Assistant, tr("Assistant"), assistant)};
	column->addStretch();
	body->addLayout(column);
	body->addWidget(pages, 1);
	layout->addLayout(body, 1);
	const int page = std::clamp(int(config_get_int(App()->GetUserConfig(), "LiveStudio", "Page")), 0,
				    int(buttons.size()) - 1);
	buttons[page]->setChecked(true);
	pages->setCurrentIndex(page);

	connect(listen, &ListenPage::ListeningChanged, listenButton, &RailButton::SetNotice);
	connect(assistant, &AssistantPage::Excerpt, excerpts, [buttons, excerpts](const QString &text) {
		buttons[4]->click();
		excerpts->Add(text);
	});
	connect(assistant, &AssistantPage::Slides, slides,
		[buttons, slides](const QString &name, const QStringList &texts, bool titled) {
			if (slides->Make(name, texts, titled)) {
				buttons[3]->click();
			}
		});
	connect(assistant, &AssistantPage::Announcement, alerts, [buttons, alerts](const QString &text) {
		buttons[6]->click();
		alerts->Suggest(text);
	});
	RailButton *alertButton = buttons[6];
	connect(&AlertStage::Get(), &AlertStage::Changed, alertButton,
		[alertButton] { alertButton->SetNotice(AlertStage::Get().Running()); });
	RailButton *timerButton = buttons[5];
	ServiceTimer &timer = TimerStage::Get().Timer();
	connect(&timer, &ServiceTimer::Changed, timerButton, [timerButton, &timer] {
		timerButton->SetNotice(timer.Running());
		timerButton->setText(timer.Started() ? timer.Text() : tr("Timer"));
	});
	connect(previous, &QPushButton::clicked, this, [this] { presenter->Step(-1); });
	connect(next, &QPushButton::clicked, this, [this] { presenter->Step(1); });
	connect(show, &QPushButton::clicked, presenter, &Presenter::ShowStaged);
	connect(clear, &QPushButton::clicked, presenter, &Presenter::Clear);
	connect(ready, &MonitorView::Activated, presenter, &Presenter::ShowStaged);
	connect(route, &QComboBox::activated, this, [this, route] { presenter->SetRoute(route->currentData().toInt()); });
	connect(presenter, &Presenter::Changed, this, &PresenterPanel::Refresh);
	connect(&ScriptureStage::Get(), &ScriptureStage::Changed, this, &PresenterPanel::Refresh);
	connect(App(), &OBSApp::StyleChanged, this, &PresenterPanel::Refresh);
	connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
		if (AppearanceMode() == "system") {
			SetAppearanceMode("system");
			Refresh();
		}
	});
	connect(&Account::Get(), &Account::Changed, this, &PresenterPanel::ShowPlan);
	Refresh();
	ShowPlan();
}

QWidget *PresenterPanel::LockedPage()
{
	auto *page = new QWidget();
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(16, 16, 16, 16);
	layout->addStretch(1);
	auto *card = new QFrame();
	card->setObjectName("liveCard");
	auto *inside = new QVBoxLayout(card);
	inside->setContentsMargins(20, 20, 20, 20);
	inside->setSpacing(10);
	auto *title = new QLabel(tr("The Worship Desk starts at Silver"));
	title->setProperty("class", "text-large");
	title->setWordWrap(true);
	inside->addWidget(title);
	auto line = [&](const QString &plan, const QString &text) {
		auto *label = new QLabel(QString("<b>%1</b><br>%2").arg(plan, text));
		label->setTextFormat(Qt::RichText);
		label->setWordWrap(true);
		inside->addWidget(label);
	};
	line(tr("Silver"), tr("Bible verses, songs, slides, excerpts, service timer, scrolling alerts and the assistant"));
	line(tr("Gold"), tr("LiveStudio listens: transcripts, and verses and songs found as they are spoken or sung"));
	line(tr("Diamond"), tr("Listening in Yoruba, Igbo and Hausa, and as many platforms as you like"));
	auto *free = new QLabel(tr("In Free you have scenes, recording, one overlay and streaming to one platform."));
	free->setWordWrap(true);
	free->setProperty("class", "text-muted");
	inside->addWidget(free);
	auto *plans = new QPushButton(tr("See plans"));
	plans->setObjectName("livePrimary");
	auto *sign = new QPushButton(tr("I have a plan: sign in"));
	inside->addWidget(plans);
	inside->addWidget(sign);
	connect(plans, &QPushButton::clicked, this, [] { Account::Get().OpenSite("/pricing"); });
	connect(sign, &QPushButton::clicked, this, [] { Account::Get().SignIn(); });
	auto showSign = [sign] { sign->setVisible(!Account::Get().SignedIn()); };
	connect(&Account::Get(), &Account::Changed, sign, showSign);
	showSign();
	layout->addWidget(card);
	layout->addStretch(2);
	return page;
}

void PresenterPanel::ShowPlan()
{
	const bool busy = presenter->OnAir().Valid() || presenter->TimerShown() || AlertStage::Get().Running() ||
			  listen->Listening();
	const bool lock = !Account::Get().Allowed().service && !busy;
	desk->setVisible(!lock);
	locked->setVisible(lock);
}

void PresenterPanel::Refresh()
{
	if (Account::Get().Available()) {
		ShowPlan();
	}
	ready->SetContent(presenter->Staged());
	onAir->SetContent(presenter->OnAir());
	readyLabel->setText(presenter->Staged().label);
	onAirLabel->setText(presenter->OnAir().label);
	show->setEnabled(presenter->Staged().Valid());
	clear->setEnabled(presenter->OnAir().Valid());
}

void PresenterPanel::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	/* Icons without names leave the pages more room, and in a low window
	 * the pages matter more than the pictures. */
	const int icon = height() < 600 ? 28 : width() < 420 || height() < 700 ? 38 : 0;
	for (RailButton *button : rail) {
		button->SetSmall(icon);
	}
	const int picture = height() < 600 ? 72 : height() < 760 ? 112 : 1000;
	ready->SetTallest(picture);
	onAir->SetTallest(picture);
}

} // namespace Live
