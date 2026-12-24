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

#include "VersePicker.hpp"

#include <QHBoxLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "moc_VersePicker.cpp"

namespace Live {

/* Cells share the whole width, however wide the dock is. */
class WideGrid : public QListWidget {
	const QSize cell;

	void Fit()
	{
		const int room = viewport()->width() - 2;
		const int columns = std::max(1, room / cell.width());
		const QSize size(std::max(cell.width(), room / columns), cell.height());
		if (size == gridSize()) {
			return;
		}
		for (int i = 0; i < count(); i++) {
			item(i)->setSizeHint(size - QSize(4, 4));
		}
		setGridSize(size);
	}

public:
	explicit WideGrid(const QSize &cell_) : cell(cell_) {}

protected:
	void resizeEvent(QResizeEvent *event) override
	{
		Fit();
		QListWidget::resizeEvent(event);
	}
};

static QListWidget *MakeGrid(const QSize &cell, const QString &name)
{
	auto *list = new WideGrid(cell);
	list->setViewMode(QListView::IconMode);
	list->setGridSize(cell);
	list->setResizeMode(QListView::Adjust);
	list->setMovement(QListView::Static);
	list->setUniformItemSizes(true);
	list->setAccessibleName(name);
	return list;
}

static void AddCell(QListWidget *list, const QString &text, int value)
{
	auto *item = new QListWidgetItem(text);
	item->setData(Qt::UserRole, value);
	item->setTextAlignment(Qt::AlignCenter);
	item->setToolTip(text);
	item->setSizeHint(list->gridSize() - QSize(4, 4));
	list->addItem(item);
}

static const QSize kBookCell(116, 32);
static const QSize kChapterCell(46, 36);

VersePicker::VersePicker(std::function<int(int, int)> last_, std::function<QString(const Reference &)> text_,
			 QWidget *parent)
	: QWidget(parent),
	  last(std::move(last_)),
	  text(std::move(text_))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 4, 0, 0);
	auto *trail = new QHBoxLayout();
	auto button = [&](const QString &label, const QString &tip) {
		auto *result = new QToolButton();
		result->setText(label);
		result->setToolTip(tip);
		result->setAccessibleName(tip);
		trail->addWidget(result);
		return result;
	};
	allBooks = button(tr("Books"), tr("Choose another book"));
	bookButton = button(QString(), tr("Choose another chapter"));
	trail->addStretch();
	earlier = button("◀", tr("Previous chapter"));
	later = button("▶", tr("Next chapter"));
	layout->addLayout(trail);

	pages = new QStackedWidget();
	books = MakeGrid(kBookCell, tr("Books of the Bible"));
	chapters = MakeGrid(kChapterCell, tr("Chapters"));
	verses = new QListWidget();
	verses->setAccessibleName(tr("Verses"));
	verses->setWordWrap(true);
	verses->setSpacing(1);
	verses->setSelectionMode(QAbstractItemView::ContiguousSelection);
	verses->setToolTip(tr("Hold Shift to choose several verses"));
	pages->addWidget(books);
	pages->addWidget(chapters);
	pages->addWidget(verses);
	layout->addWidget(pages, 1);

	auto openBook = [this](QListWidgetItem *item) { OpenBook(item->data(Qt::UserRole).toInt()); };
	auto openChapter = [this](QListWidgetItem *item) { OpenChapter(item->data(Qt::UserRole).toInt()); };
	connect(books, &QListWidget::itemClicked, this, openBook);
	connect(books, &QListWidget::itemActivated, this, openBook);
	connect(chapters, &QListWidget::itemClicked, this, openChapter);
	connect(chapters, &QListWidget::itemActivated, this, openChapter);
	connect(verses, &QListWidget::itemClicked, this, [this] { emit Picked(Selected()); });
	connect(verses, &QListWidget::itemActivated, this, [this] { emit Activated(Selected()); });
	connect(allBooks, &QToolButton::clicked, this, [this] { OpenBook(0); });
	connect(bookButton, &QToolButton::clicked, this, [this] { OpenBook(book); });
	connect(earlier, &QToolButton::clicked, this, [this] { Turn(-1); });
	connect(later, &QToolButton::clicked, this, [this] { Turn(1); });
	FillBooks();
	OpenBook(0);
}

void VersePicker::FillBooks()
{
	books->clear();
	for (int i = 1; i <= 66; i++) {
		if (last(i, 1) > 0) {
			AddCell(books, BookName(i), i);
		}
	}
}

void VersePicker::OpenBook(int next)
{
	book = next;
	chapter = 0;
	bookButton->setVisible(book > 0);
	earlier->hide();
	later->hide();
	if (!book) {
		pages->setCurrentWidget(books);
		return;
	}
	bookButton->setText(BookName(book));
	chapters->clear();
	for (int i = 1; last(book, i) > 0; i++) {
		AddCell(chapters, QString::number(i), i);
	}
	pages->setCurrentWidget(chapters);
	chapters->setFocus();
}

void VersePicker::OpenChapter(int next)
{
	chapter = next;
	bookButton->setText(QString("%1 %2").arg(BookName(book)).arg(chapter));
	earlier->show();
	later->show();
	earlier->setEnabled(chapter > 1);
	later->setEnabled(last(book, chapter + 1) > 0);
	FillVerses();
	verses->scrollToTop();
	pages->setCurrentWidget(verses);
	verses->setFocus();
	emit ChapterOpened(book, chapter);
}

void VersePicker::FillVerses()
{
	const int row = verses->currentRow();
	verses->clear();
	for (int i = 1; i <= last(book, chapter); i++) {
		auto *item = new QListWidgetItem(QString("%1  %2").arg(i).arg(text({book, chapter, i, 0})));
		item->setData(Qt::UserRole, i);
		verses->addItem(item);
	}
	verses->setCurrentRow(row, QItemSelectionModel::NoUpdate);
}

void VersePicker::Turn(int direction)
{
	if (last(book, chapter + direction) > 0) {
		OpenChapter(chapter + direction);
	}
}

Reference VersePicker::Selected() const
{
	int first = 0, end = 0;
	for (const QListWidgetItem *item : verses->selectedItems()) {
		const int verse = item->data(Qt::UserRole).toInt();
		first = first ? std::min(first, verse) : verse;
		end = std::max(end, verse);
	}
	return {book, chapter, first, end > first ? end : 0};
}

void VersePicker::Refresh()
{
	FillBooks();
	if (book && last(book, 1) <= 0) {
		OpenBook(0);
	} else if (chapter) {
		FillVerses();
	}
}

void VersePicker::Open(const Reference &reference)
{
	if (last(reference.book, reference.chapter) <= 0) {
		return;
	}
	OpenBook(reference.book);
	OpenChapter(reference.chapter);
	const QSignalBlocker blocker(verses);
	verses->setCurrentRow(std::max(0, reference.verse - 1));
}

} // namespace Live
