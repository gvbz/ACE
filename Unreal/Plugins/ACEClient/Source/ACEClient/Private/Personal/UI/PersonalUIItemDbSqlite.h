#pragma once

#include "CoreMinimal.h"

/**
 * New interface, item database: a read-only reader of the SQLite file format (https://www.sqlite.org/fileformat.html), as the Global
 * Inventory plugin's VGI_Import.html reads one (sqliteTables): the header, the schema on page 1, table b-trees (interior and leaf
 * pages), records with every serial type, and payloads that go on in overflow pages. No library, no writing, nothing cached on disk.
 * Index pages, free pages and the WAL file are not read (a table is read by its own b-tree). Text in UTF-8 or UTF-16.
 * Every read is checked against the file's size: a damaged file gives an error, not a crash.
 */
namespace PersonalUIItemDbSqlite
{
	struct FValue
	{
		enum class EType : uint8 { Null, Int, Float, Text, Blob };
		EType Type = EType::Null;
		int64 Int = 0;
		double Float = 0.0;
		FString Text;
		TArray<uint8> Blob;

		bool IsNull() const { return Type == EType::Null; }
		/** An integer, or a float made whole; 0 otherwise. */
		int64 AsInt() const { return Type == EType::Int ? Int : Type == EType::Float ? int64(Float) : 0; }
	};

	class FReader
	{
	public:
		/** False with a reason: not a SQLite file, a page size it cannot have, a schema it cannot read. */
		bool Open(TArray<uint8> InBytes, FString& OutError);

		bool HasTable(const FString& Table) const;
		/** The columns of a table, from its CREATE TABLE text. */
		TArray<FString> Columns(const FString& Table) const;
		/**
		 * Each row of a table in rowid order, its values in the columns' order (a column declared INTEGER PRIMARY KEY gets the rowid,
		 * as SQLite gives it). False with a reason when a page or record cannot be read.
		 */
		bool ReadTable(const FString& Table, TFunctionRef<void(int64 RowId, const TArray<FValue>& Values)> Each, FString& OutError) const;

		int32 PageSize() const { return PageSizeBytes; }
		int32 NumPages() const { return Bytes.Num() / FMath::Max(1, PageSizeBytes); }

	private:
		struct FTable
		{
			int64 Root = 0;
			FString Sql;
			TArray<FString> Columns;
			/** The column that is the rowid (INTEGER PRIMARY KEY); INDEX_NONE: none. */
			int32 RowIdColumn = INDEX_NONE;
		};
		bool Walk(int64 Root, TFunctionRef<bool(int64 RowId, const TArray<FValue>& Values)> Each, FString& OutError) const;
		bool Payload(int64 At, int64 Size, TArray<uint8>& Out, FString& OutError) const;
		bool Record(const TArray<uint8>& Data, TArray<FValue>& Out) const;

		TArray<uint8> Bytes;
		int32 PageSizeBytes = 0;
		int32 Usable = 0;
		/** 1 UTF-8, 2 UTF-16le, 3 UTF-16be. */
		int32 Encoding = 1;
		TMap<FString, FTable> Tables;
	};

	/** The column names in a CREATE TABLE text, and which one is INTEGER PRIMARY KEY (INDEX_NONE: none). */
	TArray<FString> ParseColumns(const FString& Sql, int32& OutRowIdColumn);
}
