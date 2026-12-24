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

#include "BiblePage.hpp"
#include "BibleShelf.hpp"
#include "Options.hpp"
#include "ScriptureSource.hpp"
#include "VersePicker.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "moc_BiblePage.cpp"

namespace Live {

static constexpr int kReferenceRole = Qt::UserRole + 1;

static QVariant Pack(const Reference &r)
{
	return QVariantList{r.book, r.chapter, r.verse, r.lastVerse};
}

static Reference Unpack(const QVariant &value)
{
	QVariantList list = value.toList();
	return list.size() == 4 ? Reference{list[0].toInt(), list[1].toInt(), list[2].toInt(), list[3].toInt()}
				: Reference{};
}

BiblePage::BiblePage(Presenter *presenter_, QWidget *parent) : QWidget(parent), presenter(presenter_)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	search = new QLineEdit();
	search->setObjectName("liveSearch");
	search->setPlaceholderText(tr("John 3:16, or words from a verse"));
	search->setAccessibleName(tr("Find a verse"));
	search->setClearButtonEnabled(true);
	layout->addWidget(search);

	auto *top = new QHBoxLayout();
	translations = new QComboBox();
	translations->setAccessibleName(tr("Bible"));
	translations->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	seconds = new QComboBox();
	seconds->setAccessibleName(tr("Second Bible"));
	seconds->setToolTip(tr("Shown below the first one, for a congregation with two languages"));
	seconds->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	top->addWidget(translations, 1);
	top->addWidget(seconds, 1);
	layout->addLayout(top);

	auto *tabs = new QTabWidget();
	picker = new VersePicker(
		[this](int book, int chapter) { return translation ? translation->LastVerse(book, chapter) : 0; },
		[this](const Reference &reference) { return MainText(reference); });
	tabs->addTab(picker, tr("Browse"));
	results = new QListWidget();
	queue = new QListWidget();
	queue->setDragDropMode(QAbstractItemView::InternalMove);
	tabs->addTab(results, tr("Found"));
	auto *queuePage = new QWidget();
	auto *queueLayout = new QVBoxLayout(queuePage);
	queueLayout->setContentsMargins(0, 0, 0, 0);
	queueLayout->addWidget(queue);
	auto *queueButtons = new QHBoxLayout();
	auto *remove = new QPushButton(tr("Remove"));
	auto *clear = new QPushButton(tr("Clear list"));
	queueButtons->addWidget(remove);
	queueButtons->addWidget(clear);
	queueLayout->addLayout(queueButtons);
	tabs->addTab(queuePage, tr("Run list"));
	layout->addWidget(tabs, 1);

	auto *actions = new QHBoxLayout();
	auto *enqueue = new QPushButton(tr("Add to run list"));
	follow = new QCheckBox(tr("Show as soon as I click"));
	actions->addWidget(follow, 1);
	actions->addWidget(enqueue);
	layout->addLayout(actions);

	auto *lookRow = new QHBoxLayout();
	looks = new QComboBox();
	looks->setAccessibleName(tr("Theme"));
	auto *edit = new QPushButton(tr("Edit theme…"));
	lookRow->addWidget(new QLabel(tr("Theme")));
	lookRow->addWidget(looks, 1);
	lookRow->addWidget(edit);
	layout->addLayout(lookRow);
	status = new QLabel();
	status->setWordWrap(true);
	status->hide();
	layout->addWidget(status);

	connect(translations, &QComboBox::activated, this,
		[this] { Options::Get().SetText("Translation", translations->currentData().toString()); });
	connect(seconds, &QComboBox::activated, this,
		[this] { Options::Get().SetText("SecondBible", seconds->currentData().toString()); });
	follow->setChecked(Options::Get().Bool("ShowOnClick"));
	connect(follow, &QCheckBox::toggled, this, [](bool on) { Options::Get().SetBool("ShowOnClick", on); });
	connect(&Options::Get(), &Options::Changed, this, [this](const QString &key) {
		if (key == "Translation" || key == "SecondBible") {
			LoadBibles();
			Redraw();
		} else if (key == "VerseNumbers" || key == "BibleName" || key == "VersesPerSlide") {
			Redraw();
		} else if (key == "ShowOnClick") {
			follow->setChecked(Options::Get().Bool("ShowOnClick"));
		}
	});
	BibleShelf &shelf = BibleShelf::Get();
	connect(&shelf, &BibleShelf::Changed, this, &BiblePage::LoadBibles);
	connect(&shelf, &BibleShelf::ChapterReady, this, [this](const QString &id, int book, int chapter) {
		if (id != mainId && id != secondId) {
			return;
		}
		status->hide();
		picker->Refresh();
		if (picked.book == book && picked.chapter == chapter) {
			Redraw();
		}
	});
	connect(&shelf, &BibleShelf::ChapterFailed, this, [this](const QString &id) {
		const Bible *bible = BibleShelf::Get().Find(id);
		status->setText(tr("%1 could not be reached. %2 is shown instead.")
					.arg(bible ? bible->name : tr("The Bible"), translation ? translation->name : QString()));
		status->show();
	});
	connect(picker, &VersePicker::Picked, this, &BiblePage::Pick);
	connect(picker, &VersePicker::Activated, this, [this](const Reference &reference) {
		picked = reference;
		presenter->Show(Passage(reference));
	});
	connect(picker, &VersePicker::ChapterOpened, this, &BiblePage::Fetch);
	auto *delay = new QTimer(this);
	delay->setSingleShot(true);
	delay->setInterval(150);
	connect(delay, &QTimer::timeout, this, &BiblePage::RunSearch);
	/* Typing shows what is found, wherever the operator was. */
	connect(search, &QLineEdit::textChanged, tabs,
		[this, tabs](const QString &text) { tabs->setCurrentWidget(text.isEmpty() ? static_cast<QWidget *>(picker) : results); });
	connect(search, &QLineEdit::textChanged, delay, qOverload<>(&QTimer::start));
	connect(search, &QLineEdit::returnPressed, this, [this, delay] {
		delay->stop();
		RunSearch();
		if (results->count()) {
			/* Enter makes the best match ready, a second Enter shows it. */
			const Reference first = Unpack(results->item(0)->data(kReferenceRole));
			if (first == picked && presenter->Staged().kind == Content::Kind::Scripture) {
				presenter->ShowStaged();
			} else {
				Pick(first);
			}
		}
	});
	ConnectList(results);
	ConnectList(queue);
	connect(enqueue, &QPushButton::clicked, this, [this, tabs, queuePage] {
		if (picked.Valid()) {
			AddItem(queue, picked);
			tabs->setTabText(tabs->indexOf(queuePage), tr("Run list (%1)").arg(queue->count()));
		}
	});
	auto count = [this, tabs, queuePage] {
		tabs->setTabText(tabs->indexOf(queuePage), queue->count() ? tr("Run list (%1)").arg(queue->count()) : tr("Run list"));
	};
	connect(remove, &QPushButton::clicked, this, [this, count] {
		delete queue->currentItem();
		count();
	});
	connect(clear, &QPushButton::clicked, this, [this, count] {
		queue->clear();
		count();
	});
	connect(looks, &QComboBox::activated, this, [this] {
		ScriptureStage::Get().SetActiveTheme(looks->currentText());
		presenter->Stage(presenter->Staged());
	});
	connect(edit, &QPushButton::clicked, this, [this] {
		const QString name = EditLook(this, looks->currentText());
		if (!name.isEmpty()) {
			ScriptureStage::Get().SetActiveTheme(name);
			FillLooks(looks, name, false);
			presenter->Stage(presenter->Staged());
		}
	});
	auto fillLooks = [this] {
		FillLooks(looks, ScriptureStage::Get().ActiveTheme(), false);
	};
	connect(&ScriptureStage::Get(), &ScriptureStage::ThemesChanged, this, fillLooks);
	connect(&ScriptureStage::Get(), &ScriptureStage::ActiveChanged, this, [this, fillLooks] {
		fillLooks();
		presenter->Stage(presenter->Staged());
	});

	FillLooks(looks, ScriptureStage::Get().ActiveTheme(), false);
	LoadBibles();
}

void BiblePage::ConnectList(QListWidget *list)
{
	list->setWordWrap(true);
	list->setSpacing(1);
	connect(list, &QListWidget::itemClicked, this,
		[this](QListWidgetItem *item) { Pick(Unpack(item->data(kReferenceRole))); });
	connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		picked = Unpack(item->data(kReferenceRole));
		presenter->Show(Passage(picked));
	});
}

void BiblePage::Pick(const Reference &reference)
{
	picked = reference;
	const Content content = Passage(reference);
	if (follow->isChecked()) {
		presenter->Show(content);
	} else {
		presenter->Stage(content);
	}
}

/* From the chosen Bible, or from the one on this computer until the chapter
 * has arrived. */
QString BiblePage::MainText(const Reference &reference) const
{
	const BibleShelf &shelf = BibleShelf::Get();
	if (mainId.startsWith("web:") && shelf.HasChapter(mainId, reference.book, reference.chapter)) {
		QStringList parts;
		for (int verse = std::max(reference.verse, 1); verse <= std::max(reference.verse, reference.lastVerse);
		     verse++) {
			parts << shelf.OnlineVerse(mainId, reference.book, reference.chapter, verse);
		}
		parts.removeAll(QString());
		return parts.join(' ');
	}
	return translation ? translation->Passage(reference) : QString();
}

void BiblePage::Fetch(int book, int chapter)
{
	for (const QString &id : {mainId, secondId}) {
		if (id.startsWith("web:")) {
			BibleShelf::Get().FetchChapter(id, book, chapter);
		}
	}
}

static QString Superscript(int number)
{
	static const char16_t digits[] = u"⁰¹²³⁴⁵⁶⁷⁸⁹";
	QString text = QString::number(number);
	for (QChar &c : text) {
		c = digits[c.digitValue()];
	}
	return text;
}

Content BiblePage::Passage(const Reference &whole, int from)
{
	Content content;
	picked = whole;
	Fetch(whole.book, whole.chapter);
	const Options &options = Options::Get();
	const int start = std::max(whole.verse, 1), last = std::max(whole.lastVerse, start);
	const int first = std::clamp(from, start, last), per = options.Int("VersesPerSlide");
	const int end = per > 0 ? std::min(last, first + per - 1) : last;
	const Reference shown{whole.book, whole.chapter, first, end > first ? end : 0};

	/* Verse by verse, so that each can have its number. */
	auto join = [&](const std::function<QString(const Reference &)> &textOf) {
		QStringList parts;
		for (int verse = first; verse <= end; verse++) {
			const QString text = textOf({whole.book, whole.chapter, verse, 0});
			if (!text.isEmpty()) {
				parts << (end > first && options.Bool("VerseNumbers") ? Superscript(verse) + ' ' + text
											 : text);
			}
		}
		return parts.join(' ');
	};
	const QString text = join([this](const Reference &reference) { return MainText(reference); });
	if (text.isEmpty()) {
		return content;
	}
	const BibleShelf &shelf = BibleShelf::Get();
	QStringList names, rights;
	const Bible *online = mainId.startsWith("web:") && shelf.HasChapter(mainId, whole.book, whole.chapter)
				      ? shelf.Find(mainId)
				      : nullptr;
	names << (online ? online->name : translation->name);
	content.text = text;
	if (online) {
		rights << online->notice;
	}
	if (!secondId.isEmpty() && secondId != mainId) {
		const bool web = secondId.startsWith("web:");
		const QString below = join([&](const Reference &r) {
			return web                ? shelf.OnlineVerse(secondId, r.book, r.chapter, r.verse)
			       : secondText ? secondText->Passage(r)
						  : QString();
		});
		const Bible *bible = shelf.Find(secondId);
		if (!below.isEmpty() && bible) {
			content.text += "\n\n" + below;
			names << bible->name;
			if (web) {
				rights << bible->notice;
			}
		}
	}
	content.kind = Content::Kind::Scripture;
	content.label = whole.Text();
	content.caption = shown.Text();
	/* Licensed Bibles must always be named. */
	content.credit = options.Bool("BibleName") || !rights.isEmpty() ? names.join(" / ") : QString();
	content.rights = rights.join("  ");
	content.step = [this, whole, shown, start, last, first, end, per](int direction) {
		if (direction > 0 && end < last) {
			presenter->Put(Passage(whole, end + 1));
			return;
		}
		if (direction < 0 && first > start) {
			presenter->Put(Passage(whole, std::max(start, first - per)));
			return;
		}
		Reference next = shown;
		if (translation && translation->Step(next, direction)) {
			picked = next;
			presenter->Put(Passage(next));
		}
	};
	return content;
}

bool BiblePage::SwitchBible(const QString &spoken)
{
	static const QRegularExpression command("\\b(?:switch|change) to (?:the )?(.+?)(?: (?:version|translation|bible))?[.!]?$",
						QRegularExpression::CaseInsensitiveOption);
	const auto match = command.match(spoken.trimmed());
	if (!match.hasMatch()) {
		return false;
	}
	const QString wanted = match.captured(1).toLower();
	if (wanted.size() < 3) {
		return false;
	}
	for (const Bible &bible : BibleShelf::Get().Bibles()) {
		if (bible.name.toLower() == wanted || bible.title.toLower().contains(wanted)) {
			Options::Get().SetText("Translation", bible.id);
			return true;
		}
	}
	return false;
}

/* The passage in use again, after the Bible or a setting changed. */
void BiblePage::Redraw()
{
	RunSearch();
	picker->Refresh();
	if (!picked.Valid()) {
		return;
	}
	const QString label = picked.Text();
	if (presenter->OnAir().kind == Content::Kind::Scripture && presenter->OnAir().label == label) {
		presenter->Show(Passage(picked));
	} else if (presenter->Staged().kind == Content::Kind::Scripture && presenter->Staged().label == label) {
		presenter->Stage(Passage(picked));
	}
}

void BiblePage::RunSearch()
{
	results->clear();
	const QString text = search->text().trimmed();
	if (text.isEmpty() || !translation) {
		return;
	}
	for (Detection &detection : ParseReferences(text)) {
		if (detection.reference.verse == 0) {
			/* A chapter on its own lists its verses. */
			const int last = translation->LastVerse(detection.reference.book, detection.reference.chapter);
			for (int verse = 1; verse <= last; verse++) {
				detection.reference.verse = verse;
				AddItem(results, detection.reference);
			}
		} else {
			AddItem(results, detection.reference);
		}
	}
	if (!results->count()) {
		for (const Detection &detection : translation->Search(text, 25)) {
			AddItem(results, detection.reference);
		}
	}
}

void BiblePage::AddItem(QListWidget *list, const Reference &reference)
{
	const QString text = MainText(reference);
	if (!text.isEmpty()) {
		auto *item = new QListWidgetItem(reference.Text() + "\n" + text);
		item->setData(kReferenceRole, Pack(reference));
		list->addItem(item);
	}
}

/* ------------------------------------------------------------------------- */

void BiblePage::LoadBibles()
{
	BibleShelf &shelf = BibleShelf::Get();
	QString wanted = Options::Get().Text("Translation");
	if (!shelf.Find(wanted)) {
		wanted = shelf.DefaultId();
	}
	QString second = Options::Get().Text("SecondBible");
	if (!shelf.Find(second)) {
		second.clear();
	}
	shelf.Fill(translations, wanted);
	shelf.Fill(seconds, second, tr("No second Bible"));
	/* Words are always looked up in a Bible on this computer. */
	const QString local = wanted.startsWith("web:") ? shelf.DefaultId() : wanted;
	if (local != localId || !translation) {
		translation = shelf.Load(local, true);
		localId = local;
	}
	if (second != secondId) {
		secondText = second.isEmpty() || second.startsWith("web:") ? nullptr : shelf.Load(second, false);
	}
	mainId = wanted;
	secondId = second;
	if (!translation) {
		status->show();
		status->setText(tr("Import a Bible file under Settings to begin."));
	}
	picker->Refresh();
}

} // namespace Live
