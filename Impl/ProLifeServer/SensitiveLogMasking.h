#pragma once


// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QtGlobal>

// STL includes
#include <cstdio>


namespace prolife
{


/**
	Masks passwords and API keys in the messages of the server log, e.g. the key of the AI assistant
	that an administrator enters in the configuration of the organization.
*/
inline QString MaskSensitiveMessage(const QString& message)
{
	QString masked = message;

	static const QRegularExpression jsonRegex(
				R"((\"(password|passphrase|pwd|apikey|api_key)\"\s*:\s*)\"[^\"]*\")",
				QRegularExpression::CaseInsensitiveOption);
	masked.replace(jsonRegex, "\\1\"***\"");

	static const QRegularExpression keyValueRegex(
				R"(((password|passphrase|pwd|apikey|api_key)\s*[:=]\s*)([^\s,&;]+))",
				QRegularExpression::CaseInsensitiveOption);
	masked.replace(keyValueRegex, "\\1***");

	return masked;
}


inline QtMessageHandler& PreviousMessageHandler()
{
	static QtMessageHandler handler = nullptr;

	return handler;
}


inline void MaskingMessageHandler(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
	const QString masked = MaskSensitiveMessage(message);
	if (PreviousMessageHandler() != nullptr){
		PreviousMessageHandler()(type, context, masked);

		return;
	}

	const QByteArray localMessage = masked.toLocal8Bit();
	fprintf(stderr, "%s\n", localMessage.constData());
}


inline void InstallSensitiveLogMasking()
{
	PreviousMessageHandler() = qInstallMessageHandler(MaskingMessageHandler);
}


} // namespace prolife


