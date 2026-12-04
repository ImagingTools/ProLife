#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVector>


namespace prolifedata
{


/**
	Builds a table from the documents of a collection and writes it as a CSV or XLSX file.

	Each document is one row. The columns are all the fields of the documents, as they are stored
	in the database: nested objects are flattened into columns with dotted names (Address.City),
	arrays of plain values are joined into one cell, and arrays of objects are kept as compact JSON.
	The set of columns is the union of the fields of all added documents, so a field that only some
	documents have stays empty in the other rows.

	The class depends on QtCore only, so it can be tested without a database.
*/
class CDocumentTableExporter
{
public:
	enum ExportFormat
	{
		EF_CSV,
		EF_XLSX
	};

	typedef QList<QPair<QString, QJsonValue>> FlatFields;

	CDocumentTableExporter();
	explicit CDocumentTableExporter(const QStringList& columns);

	/**
		Remove all rows and columns.
	*/
	void Reset();

	/**
		Add a document as a new row.
		\param	documentId	ID of the document in the collection, written to the column "Id".
							If the document has a field "Id" itself, the value of the document is kept.
		\param	document	Document in the form it is stored in the database.
	*/
	void AddDocument(const QByteArray& documentId, const QJsonObject& document);
	void AddRow(const QList<QJsonValue>& values);

	int GetRowCount() const;
	QStringList GetColumns() const;

	/**
		Value of a cell as it is written to a CSV file.
	*/
	QString GetCellText(int row, int column) const;

	/**
		CSV file: UTF-8 with BOM, so Excel detects the encoding, lines ending with CRLF.
		Text that starts like a formula gets a leading apostrophe, so spreadsheet programs do not run it.
	*/
	QByteArray CreateCsv(QChar separator = QLatin1Char(';')) const;

	/**
		XLSX workbook with one sheet: bold, frozen header row with an auto filter,
		numbers and booleans as typed cells, everything else as text.
	*/
	QByteArray CreateXlsx(const QString& sheetName = QString()) const;

	QByteArray CreateFile(ExportFormat format, const QString& sheetName = QString()) const;

	static bool GetFormatFromId(const QByteArray& formatId, ExportFormat& format);
	static QString GetFileExtension(ExportFormat format);
	static QByteArray GetMimeType(ExportFormat format);

	/**
		Flatten a document into a list of (column name, value) pairs; values are strings, numbers, booleans or null.
	*/
	static FlatFields FlattenDocument(const QJsonObject& document);

	/**
		Name of a column in a spreadsheet: 0 -> A, 25 -> Z, 26 -> AA.
	*/
	static QString GetColumnLetters(int column);

	/**
		Store files in a ZIP archive (deflate compressed); used for the XLSX package.
	*/
	static QByteArray CreateZip(const QList<QPair<QString, QByteArray>>& files);

	static quint32 CalculateCrc32(const QByteArray& data);

private:
	static void FlattenValue(const QString& prefix, const QJsonValue& value, FlatFields& result);
	static QString ValueToText(const QJsonValue& value);
	static QString EscapeXml(const QString& text);
	static QString CreateSheetName(const QString& sheetName);
	int EnsureColumn(const QString& columnName);
	QByteArray CreateSheetXml() const;

private:
	QStringList m_columns;
	QHash<QString, int> m_columnIndexes;
	QVector<QHash<int, QJsonValue>> m_rows;
};


} // namespace prolifedata


