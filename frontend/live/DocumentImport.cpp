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

#include "DocumentImport.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
/* C++17 only has the older coroutine header. */
#define _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Storage.h>
#elif defined(__APPLE__)
#include <ApplicationServices/ApplicationServices.h>
#include <memory>
#endif

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>

namespace Live {

static QString Tr(const char *text)
{
	return QCoreApplication::translate("Live", text);
}

#ifndef _WIN32
static QString Program(const QString &name)
{
	const QString found = QStandardPaths::findExecutable(name);
#ifdef __APPLE__
	/* Apps opened from the Finder do not get the search path of the terminal. */
	return !found.isEmpty() ? found
				: QStandardPaths::findExecutable(name, {"/Applications/LibreOffice.app/Contents/MacOS",
									"/opt/homebrew/bin", "/usr/local/bin"});
#else
	return found;
#endif
}

/* Runs a program to its end, at most three minutes. -1 when it did not finish. */
static int Run(const QString &program, const QStringList &arguments, const std::atomic<bool> &cancel, QString &output)
{
	QProcess process;
	process.setProcessChannelMode(QProcess::MergedChannels);
	process.start(program, arguments);
	for (int waited = 0; !process.waitForFinished(250); waited++) {
		if (process.state() == QProcess::NotRunning || cancel || waited > 4 * 180) {
			break;
		}
	}
	if (process.state() != QProcess::NotRunning) {
		process.kill();
		process.waitForFinished(2000);
		return -1;
	}
	output = QString::fromUtf8(process.readAll());
	return process.error() != QProcess::FailedToStart && process.exitStatus() == QProcess::NormalExit
		       ? process.exitCode()
		       : -1;
}
#endif

QString RenderPdf(const QString &path, const QString &folder, const std::atomic<bool> &cancel)
{
#ifdef _WIN32
	using namespace winrt;
	using namespace winrt::Windows::Data::Pdf;
	using namespace winrt::Windows::Storage;
	using namespace winrt::Windows::Storage::Streams;
	try {
		init_apartment();
		auto native = [](const QString &value) {
			return hstring(QDir::toNativeSeparators(value).toStdWString());
		};
		const StorageFile file = StorageFile::GetFileFromPathAsync(native(path)).get();
		const PdfDocument document = PdfDocument::LoadFromFileAsync(file).get();
		const StorageFolder target = StorageFolder::GetFolderFromPathAsync(native(folder)).get();
		for (uint32_t i = 0; i < document.PageCount() && !cancel; i++) {
			const PdfPage page = document.GetPage(i);
			const auto size = page.Size();
			const double scale = std::min(1920.0 / size.Width, 1080.0 / size.Height);
			PdfPageRenderOptions options;
			options.DestinationWidth(uint32_t(std::max(1.0, size.Width * scale)));
			options.DestinationHeight(uint32_t(std::max(1.0, size.Height * scale)));
			const QString name = QString("page-%1.png").arg(i + 1, 4, 10, QChar('0'));
			const StorageFile output =
				target.CreateFileAsync(hstring(name.toStdWString()), CreationCollisionOption::ReplaceExisting)
					.get();
			const IRandomAccessStream stream = output.OpenAsync(FileAccessMode::ReadWrite).get();
			page.RenderToStreamAsync(stream, options).get();
			stream.FlushAsync().get();
			stream.Close();
		}
		return {};
	} catch (const hresult_error &error) {
		if (uint32_t(error.code().value) == 0x8007052Bu /* wrong password */) {
			return Tr("This PDF has a password. Save a copy without one and import that.");
		}
		if (uint32_t(error.code().value) == 0x80070002u /* not found */) {
			return Tr("The file is no longer there.");
		}
		return Tr("This PDF could not be read. It may be damaged, or not be a PDF.");
	}
#elif defined(__APPLE__)
	if (!QFile::exists(path)) {
		return Tr("The file is no longer there.");
	}
	const QByteArray name = QFile::encodeName(path);
	CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8 *>(name.constData()),
							       name.size(), false);
	std::unique_ptr<CGPDFDocument, decltype(&CGPDFDocumentRelease)> document(CGPDFDocumentCreateWithURL(url),
										 CGPDFDocumentRelease);
	CFRelease(url);
	if (document && !CGPDFDocumentIsUnlocked(document.get())) {
		return Tr("This PDF has a password. Save a copy without one and import that.");
	}
	const size_t pages = document ? CGPDFDocumentGetNumberOfPages(document.get()) : 0;
	for (size_t i = 1; i <= pages && !cancel; i++) {
		CGPDFPageRef page = CGPDFDocumentGetPage(document.get(), i);
		CGRect box = CGPDFPageGetBoxRect(page, kCGPDFCropBox);
		if (CGPDFPageGetRotationAngle(page) % 180 != 0) {
			std::swap(box.size.width, box.size.height);
		}
		if (!page || box.size.width < 1 || box.size.height < 1) {
			return Tr("This PDF could not be read. It may be damaged, or not be a PDF.");
		}
		const double scale = std::min(1920.0 / box.size.width, 1080.0 / box.size.height);
		QImage image(std::max(1, int(box.size.width * scale)), std::max(1, int(box.size.height * scale)),
			     QImage::Format_ARGB32_Premultiplied);
		image.fill(Qt::white);
		CGColorSpaceRef colours = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
		CGContextRef context = CGBitmapContextCreate(image.bits(), image.width(), image.height(), 8,
							     image.bytesPerLine(), colours,
							     uint32_t(kCGImageAlphaPremultipliedFirst) |
								     uint32_t(kCGBitmapByteOrder32Host));
		CGColorSpaceRelease(colours);
		CGContextScaleCTM(context, scale, scale);
		CGContextConcatCTM(context, CGPDFPageGetDrawingTransform(page, kCGPDFCropBox,
									 CGRectMake(0, 0, box.size.width, box.size.height),
									 0, true));
		CGContextDrawPDFPage(context, page);
		CGContextRelease(context);
		if (!image.save(QDir(folder).filePath(QString("page-%1.png").arg(i, 4, 10, QChar('0'))))) {
			return Tr("The pages could not be saved. Is the disk full?");
		}
	}
	return pages ? QString() : Tr("This PDF could not be read. It may be damaged, or not be a PDF.");
#else
	const QString program = Program("pdftoppm");
	if (program.isEmpty()) {
		return Tr("Install poppler-utils to import PDF files, or import pictures instead.");
	}
	if (!QFile::exists(path)) {
		return Tr("The file is no longer there.");
	}
	/* The full path, so that a name can never look like an option. */
	QString output;
	const int code = Run(program,
			     {"-png", "-scale-to", "1920", QFileInfo(path).absoluteFilePath(),
			      QDir(folder).absoluteFilePath("page")},
			     cancel, output);
	if (code != 0 && output.contains("password", Qt::CaseInsensitive)) {
		return Tr("This PDF has a password. Save a copy without one and import that.");
	}
	return code == 0 || cancel ? QString()
				   : Tr("This PDF could not be read. It may be damaged, or not be a PDF.");
#endif
}

QString RenderPowerPoint(const QString &path, const QString &folder, const std::atomic<bool> &cancel)
{
#ifdef _WIN32
	/* The paths go through the environment, never into the script. Macros
	 * stay off, and PowerPoint is only closed if nothing else is open. */
	static const char *script =
		"$ErrorActionPreference='Stop';"
		"try{$p=New-Object -ComObject PowerPoint.Application}catch{exit 3};"
		"$p.AutomationSecurity=3;$n=0;"
		"$d=$p.Presentations.Open($env:LIVE_SOURCE,-1,0,0);"
		"try{foreach($s in $d.Slides){if($s.SlideShowTransition.Hidden){continue};$n++;"
		"$s.Export((Join-Path $env:LIVE_TARGET ('page-{0:d4}.png' -f $n)),'PNG',"
		"1920,[int](1920*$d.PageSetup.SlideHeight/$d.PageSetup.SlideWidth))}}"
		"finally{$d.Close();if($p.Presentations.Count -eq 0){$p.Quit()}}";
	QProcess process;
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	environment.insert("LIVE_SOURCE", QDir::toNativeSeparators(path));
	environment.insert("LIVE_TARGET", QDir::toNativeSeparators(folder));
	process.setProcessEnvironment(environment);
	process.setCreateProcessArgumentsModifier(
		[](QProcess::CreateProcessArguments *arguments) { arguments->flags |= 0x08000000; /* no console */ });
	process.start("powershell.exe", {"-NoProfile", "-NonInteractive", "-Command", script});
	for (int waited = 0; !process.waitForFinished(250); waited++) {
		if (process.state() == QProcess::NotRunning || cancel || waited > 4 * 180) {
			break;
		}
	}
	if (process.state() != QProcess::NotRunning) {
		process.kill();
		process.waitForFinished(2000);
		return Tr("PowerPoint did not finish in time.");
	}
	if (process.exitCode() == 3) {
		return Tr("PowerPoint is not installed here. Save the slides as PDF and import that.");
	}
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		return Tr("PowerPoint could not open this file. Save it as PDF and import that.");
	}
	return {};
#else
	const QString program = Program("soffice");
	if (program.isEmpty()) {
		return Tr("Install LibreOffice to import PowerPoint files, or save the slides as PDF and import that.");
	}
	QTemporaryDir work;
	QString output;
	/* A profile of its own, so it also works while LibreOffice is open. */
	Run(program,
	    {"-env:UserInstallation=" + QUrl::fromLocalFile(work.filePath("profile")).toString(), "--headless",
	     "--convert-to", "pdf", "--outdir", work.path(), QFileInfo(path).absoluteFilePath()},
	    cancel, output);
	const QString pdf = work.filePath(QFileInfo(path).completeBaseName() + ".pdf");
	if (cancel) {
		return {};
	}
	return QFile::exists(pdf) ? RenderPdf(pdf, folder, cancel)
				  : Tr("LibreOffice could not open this file. Save it as PDF and import that.");
#endif
}

} // namespace Live
