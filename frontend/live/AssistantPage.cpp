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

#include "AssistantPage.hpp"
#include "Account.hpp"
#include "BiblePage.hpp"
#include "ListenPage.hpp"
#include "Presenter.hpp"
#include "SpokenReferences.hpp"

#include <OBSApp.hpp>

#include <QClipboard>
#include <QComboBox>
#include <QDate>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "moc_AssistantPage.cpp"

namespace Live {

static constexpr int kLongest = 60000;
static constexpr int kPlaceRole = Qt::UserRole + 1;
static const char *const kMentioned = "mentioned";

AssistantPage::AssistantPage(Presenter *presenter_, BiblePage *bible_, ListenPage *listen, QWidget *parent)
	: QWidget(parent),
	  presenter(presenter_),
	  bible(bible_)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *what = new QHBoxLayout();
	task = new QComboBox();
	task->setAccessibleName(tr("What to write"));
	task->addItem(tr("Main points of the sermon"), "points");
	task->addItem(tr("Summary of the sermon"), "summary");
	task->addItem(tr("Slides from notes"), "slides");
	task->addItem(tr("Bible passages for a topic"), "verses");
	task->addItem(tr("Scrolling announcement"), "alert");
	task->addItem(tr("Title and description for the video"), "describe");
	task->addItem(tr("Correct the spelling"), "tidy");
	task->addItem(tr("Translate"), "translate");
	task->addItem(tr("Passages mentioned in the text (offline)"), kMentioned);
	task->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	task->setMinimumContentsLength(12);
	language = new QComboBox();
	language->setAccessibleName(tr("Translate into"));
	const std::pair<const char *, QString> languages[] = {{"English", tr("into English")},
							      {"Yoruba", tr("into Yoruba")},
							      {"Igbo", tr("into Igbo")},
							      {"Hausa", tr("into Hausa")},
							      {"Nigerian Pidgin", tr("into Pidgin")},
							      {"French", tr("into French")}};
	for (const auto &[id, name] : languages) {
		language->addItem(name, QString(id));
	}
	what->addWidget(task, 1);
	what->addWidget(language);
	layout->addLayout(what);

	text = new QPlainTextEdit();
	text->setAccessibleName(tr("Text for the assistant"));
	text->setMinimumHeight(90);
	/* Both text boxes give way before the page has to scroll. */
	text->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
	layout->addWidget(text, 2);

	auto *sources = new QHBoxLayout();
	auto *said = new QPushButton(tr("Use transcript"));
	said->setToolTip(tr("Puts in what was heard on the Listen page"));
	auto *open = new QPushButton(tr("Open text file…"));
	auto *empty = new QPushButton(tr("Clear"));
	sources->addWidget(said);
	sources->addWidget(open);
	sources->addWidget(empty);
	sources->addStretch();
	layout->addLayout(sources);

	write = new QPushButton();
	write->setObjectName("livePrimary");
	layout->addWidget(write);
	notice = new QLabel();
	notice->setWordWrap(true);
	notice->setProperty("class", "text-muted");
	layout->addWidget(notice);
	busy = new QProgressBar();
	busy->setRange(0, 0);
	busy->setTextVisible(false);
	busy->setFixedHeight(6);
	busy->setAccessibleName(tr("The assistant is writing"));
	busy->hide();
	layout->addWidget(busy);
	status = new QLabel();
	status->setWordWrap(true);
	status->hide();
	layout->addWidget(status);

	results = new QStackedWidget();
	result = new QPlainTextEdit();
	result->setAccessibleName(tr("Result"));
	result->setPlaceholderText(tr("The result appears here. Read it before you use it: the assistant can be wrong."));
	results->setMinimumHeight(110);
	results->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
	verses = new QListWidget();
	verses->setAccessibleName(tr("Bible passages: click to make ready, double-click to show"));
	verses->setWordWrap(true);
	verses->setResizeMode(QListView::Adjust);
	verses->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	verses->setSpacing(1);
	results->addWidget(result);
	results->addWidget(verses);
	layout->addWidget(results, 3);

	auto *uses = new QHBoxLayout();
	/* Short, so that all of them fit without making the desk wider. */
	slides = new QPushButton(tr("Slides…"));
	slides->setToolTip(tr("Make slides of it"));
	excerpt = new QPushButton(tr("Excerpt…"));
	excerpt->setToolTip(tr("Keeps the selected words, or everything"));
	alert = new QPushButton(tr("Alert"));
	alert->setToolTip(tr("Use it as a scrolling alert"));
	copy = new QPushButton(tr("Copy"));
	copy->setToolTip(tr("Copy the text"));
	save = new QPushButton(tr("Save…"));
	save->setToolTip(tr("Save it as a text file"));
	for (QPushButton *button : {slides, excerpt, alert, copy, save}) {
		uses->addWidget(button);
	}
	uses->addStretch();
	layout->addLayout(uses);

	connect(task, &QComboBox::currentIndexChanged, this, &AssistantPage::Update);
	connect(text, &QPlainTextEdit::textChanged, this, &AssistantPage::Update);
	connect(result, &QPlainTextEdit::textChanged, this, &AssistantPage::Update);
	connect(&Account::Get(), &Account::Changed, this, [this] {
		Update();
		if (isVisible()) {
			CheckLeft();
		}
	});
	connect(empty, &QPushButton::clicked, text, &QPlainTextEdit::clear);
	connect(said, &QPushButton::clicked, this, [this, listen] {
		/* The end of a long service matters most: it is what is on now. */
		const QString words = listen->Said().right(kLongest);
		if (words.isEmpty()) {
			status->setText(tr("Nothing was heard yet. Start listening on the Listen page."));
			status->show();
			return;
		}
		status->hide();
		text->setPlainText(words);
	});
	connect(open, &QPushButton::clicked, this, [this] {
		const QString path =
			QFileDialog::getOpenFileName(this, tr("Open text file"), QString(), tr("Text (*.txt *.md)"));
		QFile file(path);
		if (!path.isEmpty() && file.open(QIODevice::ReadOnly)) {
			text->setPlainText(QString::fromUtf8(file.read(kLongest * 4)).left(kLongest));
		}
	});
	connect(write, &QPushButton::clicked, this, &AssistantPage::Write);
	connect(verses, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { Use(item, false); });
	connect(verses, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) { Use(item, true); });
	connect(slides, &QPushButton::clicked, this, &AssistantPage::MakeSlides);
	connect(excerpt, &QPushButton::clicked, this, [this] {
		QString words = result->textCursor().selectedText().replace(QChar(0x2029), '\n');
		emit Excerpt(words.trimmed().isEmpty() ? Answer() : words);
	});
	connect(alert, &QPushButton::clicked, this, [this] { emit Announcement(Answer().simplified()); });
	connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(Answer()); });
	connect(save, &QPushButton::clicked, this, &AssistantPage::Save);
	Update();
}

QString AssistantPage::Task() const
{
	return task->currentData().toString();
}

void AssistantPage::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	CheckLeft();
}

void AssistantPage::Update()
{
	const QString now = Task();
	const bool local = now == kMentioned;
	const Account &account = Account::Get();
	language->setVisible(now == "translate");
	text->setPlaceholderText(
		now == "verses"  ? tr("The topic or the sermon, for example: hope after loss")
		: now == "alert" ? tr("What to announce, with the day, time and place")
		: now == "slides" ? tr("Your notes")
				  : tr("Paste the text, or use the transcript of the Listen page"));
	const bool working = !running.isNull();
	busy->setVisible(working);
	if (working) {
		write->setText(tr("Cancel"));
	} else if (local) {
		write->setText(tr("Find the passages"));
	} else if (account.Available() && !account.SignedIn()) {
		write->setText(tr("Sign in to use the assistant"));
	} else {
		write->setText(tr("Send and write"));
	}
	const qsizetype length = text->document()->characterCount() - 1;
	const bool signIn = !local && account.Available() && !account.SignedIn();
	write->setEnabled(working || signIn ||
			  ((local || account.Available()) && length > 0 && length <= kLongest));
	if (local) {
		notice->setText(tr("This is done on this computer. Nothing is sent."));
	} else if (!account.Available()) {
		notice->setText(tr("This copy of the app has no account website, so only the offline task works."));
	} else if (length > kLongest) {
		notice->setText(tr("The text is too long. Shorten it to %L1 characters.").arg(kLongest));
	} else {
		notice->setText(tr("The button sends the text above through our website to Anthropic, whose Claude model "
				   "writes the answer. Sound is never sent."));
	}
	task->setEnabled(!working);
	language->setEnabled(!working);

	const bool listed = results->currentWidget() == verses;
	const bool any = listed ? verses->count() > 0 : !result->document()->isEmpty();
	slides->setVisible(any && !listed && (done == "points" || done == "slides" || done == "summary" ||
					      done == "tidy" || done == "translate"));
	excerpt->setVisible(any && !listed && done != "alert" && done != "describe" && done != "slides");
	alert->setVisible(any && !listed && (done == "alert" || done == "translate"));
	copy->setVisible(any);
	save->setVisible(any);
}

void AssistantPage::CheckLeft()
{
	if (!Account::Get().Available() || !Account::Get().SignedIn() || running) {
		return;
	}
	QNetworkReply *reply = Account::Get().Fetch("assistant");
	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
		if (running || reply->error() != QNetworkReply::NoError) {
			return;
		}
		if (!answer["available"].toBool()) {
			status->setText(tr("The assistant is not set up on the website yet. The offline task works."));
		} else if (answer["limit"].toInt() == 0) {
			status->setText(tr("The assistant is part of the paid plans."));
		} else {
			status->setText(tr("%1 of %2 requests left this month.")
						.arg(answer["left"].toInt())
						.arg(answer["limit"].toInt()));
		}
		status->show();
	});
}

void AssistantPage::Write()
{
	if (running) {
		QNetworkReply *reply = running;
		running = nullptr;
		reply->abort();
		status->setText(tr("Cancelled."));
		status->show();
		Update();
		return;
	}
	if (Task() == kMentioned) {
		FindMentioned();
		return;
	}
	if (!Account::Get().SignedIn()) {
		Account::Get().SignIn();
		return;
	}
	const QString asked = Task();
	const QJsonObject question{
		{"task", asked}, {"text", text->toPlainText()}, {"language", language->currentData().toString()}};
	QNetworkReply *reply = Account::Get().Post("assistant", QJsonDocument(question).toJson(QJsonDocument::Compact),
						   150000);
	running = reply;
	status->hide();
	Update();
	connect(reply, &QNetworkReply::finished, this, [this, reply, asked] {
		if (running != reply) {
			return;
		}
		running = nullptr;
		const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
		const QString words = answer["text"].toString();
		if (reply->error() == QNetworkReply::NoError && !words.isEmpty()) {
			done = asked;
			Finish(words);
			status->setText(tr("%1 requests left this month.").arg(answer["left"].toInt()));
		} else {
			const QString message = answer["message"].toString();
			status->setText(message.isEmpty() ? tr("The website could not be reached. Try again later.")
							  : message);
		}
		status->show();
		Update();
	});
}

void AssistantPage::Finish(const QString &answer)
{
	if (done != "verses") {
		results->setCurrentWidget(result);
		result->setPlainText(answer);
		return;
	}
	verses->clear();
	for (const QString &line : answer.split('\n', Qt::SkipEmptyParts)) {
		AddVerses(line.section('|', 0, 0), line.section('|', 1).trimmed());
	}
	results->setCurrentWidget(verses);
}

/* The words always come from the chosen Bible, never from the assistant. A
 * passage that is not in it is left out. */
void AssistantPage::AddVerses(const QString &reference, const QString &reason)
{
	const Translation *translation = bible->Text();
	if (!translation) {
		return;
	}
	for (const Detection &detection : ParseReferences(reference)) {
		const Reference &r = detection.reference;
		const QString words = translation->Passage(r);
		if (words.isEmpty()) {
			continue;
		}
		auto *item = new QListWidgetItem(r.Text() + (reason.isEmpty() ? QString() : "  ·  " + reason) + "\n" +
						 words);
		item->setData(kPlaceRole, QVariantList{r.book, r.chapter, r.verse, r.lastVerse});
		verses->addItem(item);
	}
}

void AssistantPage::FindMentioned()
{
	done = kMentioned;
	verses->clear();
	QStringList found;
	Reference context;
	static const QRegularExpression sentences("[\\n.!?]+\\s");
	for (const QString &sentence : text->toPlainText().split(sentences, Qt::SkipEmptyParts)) {
		for (const Detection &detection : ParseSpoken(sentence, "mixed", &context)) {
			const QString name = detection.reference.Text();
			if (!found.contains(name)) {
				found << name;
				AddVerses(name, QString());
			}
		}
	}
	results->setCurrentWidget(verses);
	status->setText(verses->count() ? tr("Passages found: %1. Click one to make it ready.").arg(verses->count())
					: tr("No Bible passages are mentioned in this text."));
	status->show();
	Update();
}

void AssistantPage::Use(QListWidgetItem *item, bool show)
{
	const QVariantList place = item->data(kPlaceRole).toList();
	const Content content =
		bible->Passage({place[0].toInt(), place[1].toInt(), place[2].toInt(), place[3].toInt()});
	if (show) {
		presenter->Show(content);
	} else if (content.Valid()) {
		presenter->Stage(content);
	}
}

void AssistantPage::MakeSlides()
{
	static const QRegularExpression gap("\\n\\s*\\n");
	const bool titled = done == "slides";
	const QStringList parts = done == "points" ? Answer().split('\n', Qt::SkipEmptyParts)
						   : Answer().split(gap, Qt::SkipEmptyParts);
	emit Slides(task->itemText(task->findData(done)) + ' ' + QDate::currentDate().toString("d MMM"), parts, titled);
}

QString AssistantPage::Answer() const
{
	if (results->currentWidget() != verses) {
		return result->toPlainText().trimmed();
	}
	QStringList lines;
	for (int i = 0; i < verses->count(); i++) {
		lines << verses->item(i)->text();
	}
	return lines.join("\n\n");
}

void AssistantPage::Save()
{
	const QString path =
		QFileDialog::getSaveFileName(this, tr("Save text"), done + ".txt", tr("Text (*.txt)"));
	if (path.isEmpty()) {
		return;
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(Answer().toUtf8()) < 0 || !file.commit()) {
		QMessageBox::warning(this, tr("Save text"), file.errorString());
	}
}

} // namespace Live
