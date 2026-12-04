#include <prolifedata/CDocumentTableExporter.h>


// STL includes
#include <array>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QtEndian>
#include <QtCore/QtMath>


namespace prolifedata
{


namespace
{


// Excel does not accept more characters in one cell
static const int s_maxCellLength = 32767;
static const int s_maxColumnWidth = 60;


void AppendUInt16(QByteArray& data, quint16 value)
{
	data.append(char(value & 0xff));
	data.append(char((value >> 8) & 0xff));
}


void AppendUInt32(QByteArray& data, quint32 value)
{
	data.append(char(value & 0xff));
	data.append(char((value >> 8) & 0xff));
	data.append(char((value >> 16) & 0xff));
	data.append(char((value >> 24) & 0xff));
}


QString NumberToText(double value)
{
	if (qIsFinite(value) && value == qFloor(value) && qAbs(value) < 1e15){
		return QString::number(qint64(value));
	}

	return QString::number(value, 'g', 15);
}


} // namespace


// public methods

CDocumentTableExporter::CDocumentTableExporter()
{
	EnsureColumn(QStringLiteral("Id"));
}


CDocumentTableExporter::CDocumentTableExporter(const QStringList& columns)
	:m_columns(columns)
{
	for (int index = 0; index < m_columns.count(); ++index){
		m_columnIndexes.insert(m_columns[index], index);
	}
}


void CDocumentTableExporter::Reset()
{
	m_columns.clear();
	m_columnIndexes.clear();
	m_rows.clear();

	EnsureColumn(QStringLiteral("Id"));
}


void CDocumentTableExporter::AddDocument(const QByteArray& documentId, const QJsonObject& document)
{
	QHash<int, QJsonValue> row;
	row.insert(EnsureColumn(QStringLiteral("Id")), QJsonValue(QString::fromUtf8(documentId)));

	const FlatFields fields = FlattenDocument(document);
	for (const QPair<QString, QJsonValue>& field : fields){
		int columnIndex = EnsureColumn(field.first);
		if (columnIndex == 0 && ValueToText(field.second).isEmpty()){
			// keep the collection ID when the document has an empty "Id" field
			continue;
		}

		row.insert(columnIndex, field.second);
	}

	m_rows.append(row);
}


void CDocumentTableExporter::AddRow(const QList<QJsonValue>& values)
{
	QHash<int, QJsonValue> row;
	const int count = qMin(values.count(), m_columns.count());
	for (int column = 0; column < count; ++column){
		row.insert(column, values[column]);
	}
	m_rows.append(row);
}


int CDocumentTableExporter::GetRowCount() const
{
	return m_rows.count();
}


QStringList CDocumentTableExporter::GetColumns() const
{
	return m_columns;
}


QString CDocumentTableExporter::GetCellText(int row, int column) const
{
	if (row < 0 || row >= m_rows.count()){
		return QString();
	}

	return ValueToText(m_rows[row].value(column));
}


QByteArray CDocumentTableExporter::CreateCsv(QChar separator) const
{
	auto quote = [separator](const QString& text, bool isText){
		QString value = text;

		// a text starting like a formula is run by spreadsheet programs (CSV injection)
		if (isText && !value.isEmpty()){
			QChar first = value.at(0);
			if (first == QLatin1Char('=') || first == QLatin1Char('+') || first == QLatin1Char('-') ||
						first == QLatin1Char('@') || first == QLatin1Char('\t') || first == QLatin1Char('\r')){
				value.prepend(QLatin1Char('\''));
			}
		}

		if (value.contains(separator) || value.contains(QLatin1Char('"')) ||
					value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'))){
			value.replace(QLatin1String("\""), QLatin1String("\"\""));
			value = QLatin1Char('"') + value + QLatin1Char('"');
		}

		return value;
	};

	QString text;

	QStringList header;
	for (const QString& column : m_columns){
		header << quote(column, true);
	}
	text += header.join(separator) + QLatin1String("\r\n");

	for (const QHash<int, QJsonValue>& row : m_rows){
		QStringList cells;
		for (int column = 0; column < m_columns.count(); ++column){
			QJsonValue value = row.value(column);
			cells << quote(ValueToText(value), value.isString());
		}

		text += cells.join(separator) + QLatin1String("\r\n");
	}

	QByteArray retVal("\xEF\xBB\xBF");
	retVal += text.toUtf8();

	return retVal;
}


QByteArray CDocumentTableExporter::CreateXlsx(const QString& sheetName) const
{
	const QString name = CreateSheetName(sheetName);

	QByteArray contentTypes =
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
				"<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
				"<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
				"<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
				"<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
				"<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
				"<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
				"</Types>";

	QByteArray rootRels =
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
				"<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
				"<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
				"</Relationships>";

	const QString created = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	QByteArray coreProps = QString(
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
				"xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\" "
				"xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">"
				"<dc:title>%1</dc:title><dc:creator>ProLife</dc:creator>"
				"<dcterms:created xsi:type=\"dcterms:W3CDTF\">%2</dcterms:created>"
				"</cp:coreProperties>").arg(EscapeXml(name), created).toUtf8();

	QByteArray workbook = QString(
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
				"xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
				"<sheets><sheet name=\"%1\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
				"%2"
				"</workbook>")
				.arg(EscapeXml(name),
					 m_columns.isEmpty() ? QString() : QString(
							 "<definedNames><definedName name=\"_xlnm._FilterDatabase\" localSheetId=\"0\" hidden=\"1\">'%1'!$A$1:$%2$%3</definedName></definedNames>")
							 .arg(EscapeXml(QString(name).replace(QLatin1String("'"), QLatin1String("''"))), GetColumnLetters(m_columns.count() - 1))
							 .arg(m_rows.count() + 1))
				.toUtf8();

	QByteArray workbookRels =
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
				"<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
				"<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
				"</Relationships>";

	// style 0: default, style 1: bold header with a light fill
	QByteArray styles =
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
				"<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
				"<font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
				"<fills count=\"3\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>"
				"<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFE7EEF7\"/><bgColor indexed=\"64\"/></patternFill></fill></fills>"
				"<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
				"<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
				"<cellXfs count=\"2\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
				"<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\"/></cellXfs>"
				"<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
				"</styleSheet>";

	QList<QPair<QString, QByteArray>> files;
	files << qMakePair(QStringLiteral("[Content_Types].xml"), contentTypes);
	files << qMakePair(QStringLiteral("_rels/.rels"), rootRels);
	files << qMakePair(QStringLiteral("docProps/core.xml"), coreProps);
	files << qMakePair(QStringLiteral("xl/workbook.xml"), workbook);
	files << qMakePair(QStringLiteral("xl/_rels/workbook.xml.rels"), workbookRels);
	files << qMakePair(QStringLiteral("xl/styles.xml"), styles);
	files << qMakePair(QStringLiteral("xl/worksheets/sheet1.xml"), CreateSheetXml());

	return CreateZip(files);
}


QByteArray CDocumentTableExporter::CreateFile(ExportFormat format, const QString& sheetName) const
{
	if (format == EF_XLSX){
		return CreateXlsx(sheetName);
	}

	return CreateCsv();
}


bool CDocumentTableExporter::GetFormatFromId(const QByteArray& formatId, ExportFormat& format)
{
	const QByteArray id = formatId.trimmed().toLower();
	if (id == "csv"){
		format = EF_CSV;

		return true;
	}

	if (id == "xlsx" || id == "excel"){
		format = EF_XLSX;

		return true;
	}

	return false;
}


QString CDocumentTableExporter::GetFileExtension(ExportFormat format)
{
	return (format == EF_XLSX) ? QStringLiteral("xlsx") : QStringLiteral("csv");
}


QByteArray CDocumentTableExporter::GetMimeType(ExportFormat format)
{
	if (format == EF_XLSX){
		return QByteArrayLiteral("application/vnd.openxmlformats-officedocument.spreadsheetml.sheet");
	}

	return QByteArrayLiteral("text/csv");
}


CDocumentTableExporter::FlatFields CDocumentTableExporter::FlattenDocument(const QJsonObject& document)
{
	FlatFields retVal;

	for (QJsonObject::const_iterator iter = document.constBegin(); iter != document.constEnd(); ++iter){
		FlattenValue(iter.key(), iter.value(), retVal);
	}

	return retVal;
}


QString CDocumentTableExporter::GetColumnLetters(int column)
{
	QString retVal;

	int index = column + 1;
	while (index > 0){
		int remainder = (index - 1) % 26;
		retVal.prepend(QChar('A' + remainder));
		index = (index - 1) / 26;
	}

	return retVal;
}


QByteArray CDocumentTableExporter::CreateZip(const QList<QPair<QString, QByteArray>>& files)
{
	const QDateTime now = QDateTime::currentDateTime();
	const QDate date = now.date();
	const QTime time = now.time();
	const quint16 dosTime = quint16((time.hour() << 11) | (time.minute() << 5) | (time.second() / 2));
	const quint16 dosDate = quint16(((qMax(date.year(), 1980) - 1980) << 9) | (date.month() << 5) | date.day());

	QByteArray archive;
	QByteArray centralDirectory;

	for (const QPair<QString, QByteArray>& file : files){
		const QByteArray name = file.first.toUtf8();
		const QByteArray& data = file.second;
		const quint32 crc = CalculateCrc32(data);

		// qCompress gives a 4 byte length, a 2 byte zlib header, the raw deflate data and a 4 byte checksum
		QByteArray compressed = qCompress(data, 9);
		quint16 method = 8;
		if (compressed.size() > 10){
			compressed = compressed.mid(6, compressed.size() - 10);
		}

		if (compressed.size() <= 10 || compressed.size() >= data.size()){
			compressed = data;
			method = 0;
		}

		const quint32 localHeaderOffset = quint32(archive.size());

		AppendUInt32(archive, 0x04034b50);
		AppendUInt16(archive, 20);			// version needed to extract
		AppendUInt16(archive, 0x0800);		// file name is UTF-8
		AppendUInt16(archive, method);
		AppendUInt16(archive, dosTime);
		AppendUInt16(archive, dosDate);
		AppendUInt32(archive, crc);
		AppendUInt32(archive, quint32(compressed.size()));
		AppendUInt32(archive, quint32(data.size()));
		AppendUInt16(archive, quint16(name.size()));
		AppendUInt16(archive, 0);			// extra field length
		archive.append(name);
		archive.append(compressed);

		AppendUInt32(centralDirectory, 0x02014b50);
		AppendUInt16(centralDirectory, 20);	// version made by
		AppendUInt16(centralDirectory, 20);	// version needed to extract
		AppendUInt16(centralDirectory, 0x0800);
		AppendUInt16(centralDirectory, method);
		AppendUInt16(centralDirectory, dosTime);
		AppendUInt16(centralDirectory, dosDate);
		AppendUInt32(centralDirectory, crc);
		AppendUInt32(centralDirectory, quint32(compressed.size()));
		AppendUInt32(centralDirectory, quint32(data.size()));
		AppendUInt16(centralDirectory, quint16(name.size()));
		AppendUInt16(centralDirectory, 0);	// extra field length
		AppendUInt16(centralDirectory, 0);	// comment length
		AppendUInt16(centralDirectory, 0);	// disk number
		AppendUInt16(centralDirectory, 0);	// internal attributes
		AppendUInt32(centralDirectory, 0);	// external attributes
		AppendUInt32(centralDirectory, localHeaderOffset);
		centralDirectory.append(name);
	}

	const quint32 centralDirectoryOffset = quint32(archive.size());
	archive.append(centralDirectory);

	AppendUInt32(archive, 0x06054b50);
	AppendUInt16(archive, 0);
	AppendUInt16(archive, 0);
	AppendUInt16(archive, quint16(files.count()));
	AppendUInt16(archive, quint16(files.count()));
	AppendUInt32(archive, quint32(centralDirectory.size()));
	AppendUInt32(archive, centralDirectoryOffset);
	AppendUInt16(archive, 0);

	return archive;
}


quint32 CDocumentTableExporter::CalculateCrc32(const QByteArray& data)
{
	// initialized once, thread-safe (the exports of several requests may run at the same time)
	static const std::array<quint32, 256> table = []{
		std::array<quint32, 256> retVal{};
		for (quint32 i = 0; i < 256; ++i){
			quint32 value = i;
			for (int bit = 0; bit < 8; ++bit){
				value = (value & 1) ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
			}

			retVal[i] = value;
		}

		return retVal;
	}();

	quint32 crc = 0xFFFFFFFFu;
	for (char byte : data){
		crc = table[(crc ^ quint8(byte)) & 0xff] ^ (crc >> 8);
	}

	return crc ^ 0xFFFFFFFFu;
}


// private static methods

void CDocumentTableExporter::FlattenValue(const QString& prefix, const QJsonValue& value, FlatFields& result)
{
	if (value.isObject()){
		const QJsonObject object = value.toObject();
		if (object.isEmpty()){
			result.append(qMakePair(prefix, QJsonValue()));

			return;
		}

		for (QJsonObject::const_iterator iter = object.constBegin(); iter != object.constEnd(); ++iter){
			FlattenValue(prefix + QLatin1Char('.') + iter.key(), iter.value(), result);
		}

		return;
	}

	if (value.isArray()){
		const QJsonArray array = value.toArray();

		bool hasOnlyPlainValues = true;
		for (const QJsonValue& item : array){
			if (item.isObject() || item.isArray()){
				hasOnlyPlainValues = false;

				break;
			}
		}

		if (hasOnlyPlainValues){
			QStringList items;
			for (const QJsonValue& item : array){
				QString text = ValueToText(item);
				if (!text.isEmpty()){
					items << text;
				}
			}

			result.append(qMakePair(prefix, QJsonValue(items.join(QStringLiteral(", ")))));
		}
		else{
			result.append(qMakePair(prefix, QJsonValue(QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)))));
		}

		return;
	}

	result.append(qMakePair(prefix, value));
}


QString CDocumentTableExporter::ValueToText(const QJsonValue& value)
{
	switch (value.type()){
	case QJsonValue::String:
		return value.toString();
	case QJsonValue::Double:
		return NumberToText(value.toDouble());
	case QJsonValue::Bool:
		return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
	case QJsonValue::Array:
		return QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));
	case QJsonValue::Object:
		return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
	default:
		return QString();
	}
}


QString CDocumentTableExporter::EscapeXml(const QString& text)
{
	QString retVal;
	retVal.reserve(text.size());

	for (QChar character : text){
		ushort code = character.unicode();
		switch (code){
		case '&':
			retVal += QLatin1String("&amp;");
			break;
		case '<':
			retVal += QLatin1String("&lt;");
			break;
		case '>':
			retVal += QLatin1String("&gt;");
			break;
		case '"':
			retVal += QLatin1String("&quot;");
			break;
		default:
			// control characters are not allowed in XML 1.0
			if (code < 0x20 && code != '\t' && code != '\n' && code != '\r'){
				break;
			}

			if (code == 0xFFFE || code == 0xFFFF){
				break;
			}

			retVal += character;
		}
	}

	return retVal;
}


QString CDocumentTableExporter::CreateSheetName(const QString& sheetName)
{
	QString retVal = sheetName.trimmed();

	static const QString forbiddenCharacters = QStringLiteral("[]:*?/\\");
	for (QChar character : forbiddenCharacters){
		retVal.remove(character);
	}

	while (retVal.startsWith(QLatin1Char('\''))){
		retVal.remove(0, 1);
	}

	while (retVal.endsWith(QLatin1Char('\''))){
		retVal.chop(1);
	}

	retVal = retVal.left(31);
	if (retVal.isEmpty()){
		retVal = QStringLiteral("Export");
	}

	return retVal;
}


// private methods

int CDocumentTableExporter::EnsureColumn(const QString& columnName)
{
	QHash<QString, int>::const_iterator iter = m_columnIndexes.constFind(columnName);
	if (iter != m_columnIndexes.constEnd()){
		return iter.value();
	}

	int index = m_columns.count();
	m_columns.append(columnName);
	m_columnIndexes.insert(columnName, index);

	return index;
}


QByteArray CDocumentTableExporter::CreateSheetXml() const
{
	QVector<int> columnWidths(m_columns.count(), 8);
	for (int column = 0; column < m_columns.count(); ++column){
		columnWidths[column] = qMax(columnWidths[column], m_columns[column].length() + 2);
	}

	for (const QHash<int, QJsonValue>& row : m_rows){
		for (QHash<int, QJsonValue>::const_iterator iter = row.constBegin(); iter != row.constEnd(); ++iter){
			int length = ValueToText(iter.value()).length() + 2;
			if (length > columnWidths[iter.key()]){
				columnWidths[iter.key()] = qMin(length, s_maxColumnWidth);
			}
		}
	}

	auto textCell = [](const QString& reference, const QString& text, bool isHeader){
		return QString("<c r=\"%1\" t=\"inlineStr\"%2><is><t xml:space=\"preserve\">%3</t></is></c>")
					.arg(reference, isHeader ? QStringLiteral(" s=\"1\"") : QString(), EscapeXml(text.left(s_maxCellLength)));
	};

	QString xml;
	xml += QLatin1String(
				"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
				"<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
				"xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">");

	if (!m_columns.isEmpty()){
		xml += QString("<dimension ref=\"A1:%1%2\"/>").arg(GetColumnLetters(m_columns.count() - 1)).arg(m_rows.count() + 1);
	}

	xml += QLatin1String(
				"<sheetViews><sheetView workbookViewId=\"0\">"
				"<pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/>"
				"</sheetView></sheetViews>"
				"<sheetFormatPr defaultRowHeight=\"15\"/>");

	if (!m_columns.isEmpty()){
		xml += QLatin1String("<cols>");
		for (int column = 0; column < m_columns.count(); ++column){
			xml += QString("<col min=\"%1\" max=\"%1\" width=\"%2\" customWidth=\"1\"/>").arg(column + 1).arg(columnWidths[column]);
		}
		xml += QLatin1String("</cols>");
	}

	xml += QLatin1String("<sheetData>");

	xml += QLatin1String("<row r=\"1\">");
	for (int column = 0; column < m_columns.count(); ++column){
		xml += textCell(GetColumnLetters(column) + QLatin1Char('1'), m_columns[column], true);
	}
	xml += QLatin1String("</row>");

	for (int rowIndex = 0; rowIndex < m_rows.count(); ++rowIndex){
		const QHash<int, QJsonValue>& row = m_rows[rowIndex];
		const QString rowNumber = QString::number(rowIndex + 2);

		xml += QString("<row r=\"%1\">").arg(rowNumber);
		for (int column = 0; column < m_columns.count(); ++column){
			QHash<int, QJsonValue>::const_iterator iter = row.constFind(column);
			if (iter == row.constEnd() || iter.value().isNull() || iter.value().isUndefined()){
				continue;
			}

			const QJsonValue& value = iter.value();
			const QString reference = GetColumnLetters(column) + rowNumber;

			if (value.isDouble() && qIsFinite(value.toDouble())){
				xml += QString("<c r=\"%1\"><v>%2</v></c>").arg(reference, NumberToText(value.toDouble()));
			}
			else if (value.isBool()){
				xml += QString("<c r=\"%1\" t=\"b\"><v>%2</v></c>").arg(reference, value.toBool() ? QStringLiteral("1") : QStringLiteral("0"));
			}
			else{
				QString text = ValueToText(value);
				if (!text.isEmpty()){
					xml += textCell(reference, text, false);
				}
			}
		}
		xml += QLatin1String("</row>");
	}

	xml += QLatin1String("</sheetData>");

	if (!m_columns.isEmpty()){
		xml += QString("<autoFilter ref=\"A1:%1%2\"/>").arg(GetColumnLetters(m_columns.count() - 1)).arg(m_rows.count() + 1);
	}

	xml += QLatin1String("<pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/>");
	xml += QLatin1String("</worksheet>");

	return xml.toUtf8();
}


} // namespace prolifedata


