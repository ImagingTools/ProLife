// Qt includes
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtTest/QtTest>

// ProLife includes
#include <prolifedata/CDocumentTableExporter.h>

// JSON test data (moc of Qt 5 misreads raw string literals with quotes inside a Q_OBJECT file)
#include "TestData.h"


class CDocumentTableExporterTest: public QObject
{
	Q_OBJECT

private:
	static QJsonObject Parse(const char* json)
	{
		return QJsonDocument::fromJson(QByteArray(json)).object();
	}

	void FillExporter(prolifedata::CDocumentTableExporter& exporter)
	{
		exporter.AddDocument("acc-1", Parse(TestData::s_text1));
		exporter.AddDocument("acc-2", Parse(TestData::s_text2));
	}

private slots:
	void testFlattenDocument()
	{
		prolifedata::CDocumentTableExporter::FlatFields fields = prolifedata::CDocumentTableExporter::FlattenDocument(
					Parse(TestData::s_text3));

		QMap<QString, QJsonValue> map;
		for (const auto& field : fields){
			map.insert(field.first, field.second);
		}

		QCOMPARE(map.value("A").toDouble(), 1.0);
		QCOMPARE(map.value("B.C").toString(), QString("x"));
		QCOMPARE(map.value("B.D.E").toBool(), false);
		QCOMPARE(map.value("F").toString(), QString("1, 2"));
		QCOMPARE(map.value("G").toString(), QString(TestData::s_text4));
		QVERIFY(map.contains("I"));
		QVERIFY(map.value("J").isNull());
	}

	void testColumnsAreUnionOfAllDocuments()
	{
		prolifedata::CDocumentTableExporter exporter;
		FillExporter(exporter);

		QStringList columns = exporter.GetColumns();
		QCOMPARE(columns.first(), QString("Id"));
		QVERIFY(columns.contains("Address.City"));
		QVERIFY(columns.contains("Address.Street"));
		QVERIFY(columns.contains("Description"));
		QVERIFY(columns.contains("Rating"));
		QCOMPARE(exporter.GetRowCount(), 2);

		int streetColumn = columns.indexOf("Address.Street");
		QCOMPARE(exporter.GetCellText(0, streetColumn), QString("Marienplatz 1"));
		QCOMPARE(exporter.GetCellText(1, streetColumn), QString());
		QCOMPARE(exporter.GetCellText(0, 0), QString("acc-1"));
		QCOMPARE(exporter.GetCellText(0, columns.indexOf("PostalCode")), QString("80331"));
	}

	void testDocumentIdIsKeptWhenDocumentHasIdField()
	{
		prolifedata::CDocumentTableExporter exporter;
		exporter.AddDocument("collection-id", Parse(TestData::s_text5));
		exporter.AddDocument("collection-id-2", Parse(TestData::s_text6));

		QCOMPARE(exporter.GetColumns().count("Id"), 1);
		QCOMPARE(exporter.GetCellText(0, 0), QString("collection-id"));
		QCOMPARE(exporter.GetCellText(1, 0), QString("own-id"));
	}

	void testCsv()
	{
		prolifedata::CDocumentTableExporter exporter;
		FillExporter(exporter);

		QByteArray csv = exporter.CreateCsv();
		QVERIFY(csv.startsWith("\xEF\xBB\xBF"));

		QString text = QString::fromUtf8(csv.mid(3));
		QVERIFY(text.contains(QString::fromUtf8("Müller GmbH")));
		QVERIFY(text.contains("\r\n"));
		// formula is neutralised and quoted because of the inner quotes
		QVERIFY(text.contains(TestData::s_text7));
		// separator, quotes and line breaks inside a value are quoted
		QVERIFY(text.contains("\"Line 1\nLine 2; with \"\"quotes\"\"\""));
		QVERIFY(text.contains(";true;"));
		QVERIFY(text.contains("4.5"));
	}

	void testDisplayColumns()
	{
		const QStringList headings{"Customer", "Order"};
		prolifedata::CDocumentTableExporter exporter(headings);
		exporter.AddRow({QStringLiteral("Customer name"), QStringLiteral("000012")});

		QCOMPARE(exporter.GetColumns(), headings);
		QCOMPARE(exporter.CreateCsv().mid(3), QByteArray("Customer;Order\r\nCustomer name;000012\r\n"));
		QVERIFY(exporter.CreateXlsx().startsWith("PK\x03\x04"));
	}

	void testCrc32()
	{
		QCOMPARE(prolifedata::CDocumentTableExporter::CalculateCrc32("123456789"), quint32(0xCBF43926));
	}

	void testColumnLetters()
	{
		QCOMPARE(prolifedata::CDocumentTableExporter::GetColumnLetters(0), QString("A"));
		QCOMPARE(prolifedata::CDocumentTableExporter::GetColumnLetters(25), QString("Z"));
		QCOMPARE(prolifedata::CDocumentTableExporter::GetColumnLetters(26), QString("AA"));
		QCOMPARE(prolifedata::CDocumentTableExporter::GetColumnLetters(701), QString("ZZ"));
		QCOMPARE(prolifedata::CDocumentTableExporter::GetColumnLetters(702), QString("AAA"));
	}

	void testFormatIds()
	{
		prolifedata::CDocumentTableExporter::ExportFormat format;
		QVERIFY(prolifedata::CDocumentTableExporter::GetFormatFromId("CSV", format));
		QCOMPARE(format, prolifedata::CDocumentTableExporter::EF_CSV);
		QVERIFY(prolifedata::CDocumentTableExporter::GetFormatFromId("xlsx", format));
		QCOMPARE(format, prolifedata::CDocumentTableExporter::EF_XLSX);
		QVERIFY(!prolifedata::CDocumentTableExporter::GetFormatFromId("pdf", format));
	}

	void testXlsx()
	{
		prolifedata::CDocumentTableExporter exporter;
		FillExporter(exporter);

		QByteArray xlsx = exporter.CreateXlsx("Accounts [Vendors]");
		QVERIFY(xlsx.startsWith("PK\x03\x04"));

		// the file is checked further by an external reader when a path is given
		QByteArray outputPath = qgetenv("EXPORT_TEST_OUTPUT");
		if (!outputPath.isEmpty()){
			QFile file(QString::fromLocal8Bit(outputPath) + "/export.xlsx");
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(xlsx);
			file.close();

			QFile csvFile(QString::fromLocal8Bit(outputPath) + "/export.csv");
			QVERIFY(csvFile.open(QIODevice::WriteOnly));
			csvFile.write(exporter.CreateCsv());
		}
	}
};


QTEST_APPLESS_MAIN(CDocumentTableExporterTest)


#include "CDocumentTableExporterTest.moc"


