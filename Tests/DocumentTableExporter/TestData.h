#pragma once


namespace TestData
{


static const char* s_text1 = "{ \"Name\": \"Müller GmbH\", \"Email\": \"info@mueller.de\", \"IsCustomer\": true, \"PostalCode\": 80331, \"Address\": {\"City\": \"München\", \"Street\": \"Marienplatz 1\"}, \"Groups\": [\"g1\", \"g2\"], \"Contacts\": [{\"Name\": \"Anna\"}, {\"Name\": \"Ben\"}] }";

static const char* s_text2 = "{ \"Name\": \"=HYPERLINK(\\\"http://evil\\\")\", \"Description\": \"Line 1\\nLine 2; with \\\"quotes\\\"\", \"Rating\": 4.5, \"Address\": {\"City\": \"Köln\"} }";

static const char* s_text3 = "{\"A\": 1, \"B\": {\"C\": \"x\", \"D\": {\"E\": false}}, \"F\": [1, 2], \"G\": [{\"H\": 1}], \"I\": {}, \"J\": null}";

static const char* s_text4 = "[{\"H\":1}]";

static const char* s_text5 = "{\"Id\": \"\", \"Name\": \"x\"}";

static const char* s_text6 = "{\"Id\": \"own-id\"}";

static const char* s_text7 = "\"'=HYPERLINK(\"\"http://evil\"\")\"";


} // namespace TestData


