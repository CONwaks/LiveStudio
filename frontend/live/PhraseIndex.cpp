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

#include "PhraseIndex.hpp"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Live {

/* Folds common English endings, including older verb forms, so that small
 * differences between the spoken and the printed wording still match. */
static QString Stem(QString word)
{
	for (const char *suffix : {"eth", "est", "ing", "ed", "es", "s"}) {
		if (word.size() > int(strlen(suffix)) + 2 && word.endsWith(QLatin1String(suffix))) {
			word.chop(int(strlen(suffix)));
			break;
		}
	}
	if (word.size() > 3 && word.endsWith('e')) {
		word.chop(1);
	}
	return word;
}

QStringList SearchWords(const QString &text)
{
	static const QRegularExpression pattern("[\\p{L}\\p{N}]+");
	QString plain;
	/* Yoruba and Igbo are often typed and recognised without tone marks
	 * and under-dots, so compare without them. */
	for (QChar c : text.toLower().normalized(QString::NormalizationForm_D)) {
		if (c.category() != QChar::Mark_NonSpacing && c != '\'' && c != QChar(0x2019) && c != QChar(0x02BC)) {
			plain += c;
		}
	}
	QStringList result;
	auto it = pattern.globalMatch(plain);
	while (it.hasNext()) {
		result << Stem(it.next().captured());
	}
	return result;
}

QString TidyTranscript(const QString &source)
{
	static const QRegularExpression sounds("\\[[^\\]]*\\]|\\([^)]*\\)|\\*[^*]*\\*|[\u266A\u266B]");
	/* One to six words said four or more times in a row. Worship repeats a
	 * line two or three times, so keep that many. */
	static const QRegularExpression stuck("\\b((?:[\\p{L}\\p{N}']+[\\s,.!?-]+){1,6}?)\\1{3,}",
					      QRegularExpression::CaseInsensitiveOption |
						      QRegularExpression::UseUnicodePropertiesOption);
	static const QStringList invented{"thank you", "thanks for watching", "thank you for watching", "you", "bye",
					  "subtitles by the amara org community", "please subscribe", "the end"};
	QString text = source;
	text.remove(sounds);
	text = (text.simplified() + ' ').replace(stuck, "\\1\\1").simplified();

	/* " !now" and "Romans , 8": marks belong to the word before them. */
	static const QRegularExpression leading("^[\\s,.!?;:-]+"), loose("\\s+([,.!?;:])");
	text.remove(leading);
	text.replace(loose, "\\1");

	QString plain;
	for (QChar c : text.toLower()) {
		plain += c.isLetterOrNumber() ? c : QChar(' ');
	}
	plain = plain.simplified();
	return plain.isEmpty() || invented.contains(plain) ? QString() : text;
}

void PhraseIndex::Clear()
{
	texts.clear();
	words.clear();
	weights.clear();
}

int PhraseIndex::Add(const QString &text)
{
	texts.push_back(SearchWords(text));
	return int(texts.size()) - 1;
}

void PhraseIndex::Build()
{
	words.clear();
	for (int i = 0; i < int(texts.size()); i++) {
		for (const QString &word : QSet<QString>(texts[i].begin(), texts[i].end())) {
			words[word].push_back(i);
		}
	}
	weights.assign(texts.size(), 0.0f);
	for (auto it = words.cbegin(); it != words.cend(); ++it) {
		const float weight = WordWeight(it.key());
		for (int index : it.value()) {
			weights[index] += weight;
		}
	}
}

float PhraseIndex::WordWeight(const QString &word) const
{
	auto found = words.constFind(word);
	const size_t count = found == words.constEnd() ? 0 : found->size();
	return std::log(float(texts.size() + 1) / float(count + 1)) + 0.1f;
}

std::vector<PhraseIndex::Match> PhraseIndex::Search(const QString &text, int limit) const
{
	const QStringList ordered = SearchWords(text);
	const QSet<QString> query(ordered.begin(), ordered.end());
	if (query.size() < 2 || texts.empty()) {
		return {};
	}

	float total = 0.0f;
	std::vector<float> scores(texts.size(), 0.0f);
	std::vector<int> shared(texts.size(), 0);
	for (const QString &word : query) {
		const float weight = WordWeight(word);
		total += weight;
		auto found = words.constFind(word);
		if (found == words.constEnd()) {
			continue;
		}
		for (int index : *found) {
			scores[index] += weight;
			shared[index]++;
		}
	}

	std::vector<int> best;
	for (int i = 0; i < int(scores.size()); i++) {
		if (scores[i] > 0.0f) {
			best.push_back(i);
		}
	}
	const size_t keep = std::min(best.size(), size_t(60));
	std::partial_sort(best.begin(), best.begin() + keep, best.end(),
			  [&](int a, int b) { return scores[a] > scores[b]; });
	best.resize(keep);

	std::vector<Match> result;
	for (int index : best) {
		/* Share of the query that was found, share of the text that was
		 * quoted, and how much of it was said in the same order. */
		const float recall = scores[index] / total;
		const float coverage = std::min(1.0f, scores[index] / std::max(weights[index], 1.0f));
		QSet<QString> pairs;
		for (int i = 0; i + 1 < texts[index].size(); i++) {
			pairs.insert(texts[index][i] + ' ' + texts[index][i + 1]);
		}
		int matches = 0;
		for (int i = 0; i + 1 < ordered.size(); i++) {
			matches += pairs.contains(ordered[i] + ' ' + ordered[i + 1]);
		}
		const float order = float(matches) / float(std::max(qsizetype(1), ordered.size() - 1));
		/* A couple of matching words must never look like a quotation. */
		const float evidence = std::min(1.0f, float(query.size()) / 6.0f);
		const float score = (0.45f * recall + 0.2f * coverage + 0.35f * order) * (0.5f + 0.5f * evidence);
		result.push_back({index, std::min(score, 0.95f), shared[index]});
	}
	std::stable_sort(result.begin(), result.end(),
			 [](const Match &a, const Match &b) { return a.score > b.score; });
	if (int(result.size()) > limit) {
		result.resize(limit);
	}
	return result;
}

} // namespace Live
