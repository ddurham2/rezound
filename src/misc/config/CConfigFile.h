/*
 * Copyright (C) 2026 - David W. Durham
 *
 * This file is part of ReZound, an audio editing application.
 *
 * ReZound is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * ReZound is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#ifndef __CConfigFile_H__
#define __CConfigFile_H__

#include "../../../config/common.h"

#include <functional>
#include <memory>
#include <string>

#include "CDataTree.h"

/*
 * A JSON file of settings or data (the registry, presets, macros, key
 * bindings, the menu layout).
 *
 * Reading goes straight through get(), require(), exists() and childKeys(),
 * with CDataTree's rules.
 *
 * Changing it goes through a writer, so that what is on disk always matches:
 *
 *	{
 *		CConfigFile::Writer w=gSettingsRegistry->edit();
 *		w.set<int>("a" DOT "b",5);
 *		w.remove("c");
 *	} // saved here
 *
 *	gSettingsRegistry->edit().set<int>("a",5); // a single change, saved at the end of the statement
 *
 * The writer's destructor saves the file unless ignore() was called, which
 * puts back what the file held when the writer was made.  commit() saves
 * early and throws if it can't; a failure in the destructor (which mustn't
 * throw) goes to the save error handler instead.  Changes made through a
 * writer are seen by readers straight away.
 *
 * Saving writes a new file next to the old one and renames it over the old
 * one, so a full disk or a crash leaves the old file whole.
 */
class CConfigFile
{
public:
	// reads filename if it exists; throws if it can't be read or isn't valid JSON
	explicit CConfigFile(const string &filename);
	// one with no file, whose edits aren't saved (for when the real one couldn't be read)
	CConfigFile();
	CConfigFile(const CConfigFile &)=delete;
	CConfigFile &operator=(const CConfigFile &)=delete;
	virtual ~CConfigFile();

	const string &getFilename() const { return filename; }

	// a file to read from when a key doesn't exist in this one (e.g. the default key bindings); nullptr for none
	void setFallback(const CConfigFile *fallback) { tree.setFallback(fallback ? &fallback->tree : nullptr); }

	CDataTree::KeyTypes exists(const string &key) const { return tree.exists(key); }
	const vector<string> childKeys(const string &scopeKey) const { return tree.childKeys(scopeKey); }
	template<class T> T get(const string &key,const T &def) const { return tree.get<T>(key,def); }
	template<class T> T require(const string &key) const { return tree.require<T>(key); }

	// all of it, e.g. to pass to readFromFile() methods
	const CDataTree &data() const { return tree; }

	class Writer
	{
	public:
		Writer(Writer &&src);
		Writer(const Writer &)=delete;
		Writer &operator=(const Writer &)=delete;
		Writer &operator=(Writer &&)=delete;
		~Writer();

		template<class T> void set(const string &key,const T &value) { saved=false; file->tree.set<T>(key,value); }
		void remove(const string &key) { saved=false; file->tree.remove(key); }
		void clear() { saved=false; file->tree.clear(); }

		// all of it, e.g. to pass to writeToFile() methods
		CDataTree &data() { saved=false; return file->tree; }

		// saves now, throwing if it can't; the destructor saves again only if there are edits after this
		void commit();
		// undoes the edits made through this writer and doesn't save them
		void ignore();

	private:
		friend class CConfigFile;
		explicit Writer(CConfigFile *file);

		CConfigFile *file;
		unique_ptr<CDataTree> before; // for ignore()
		bool saved;	// nothing to save (just committed, or ignored)
	};

	Writer edit() { return Writer(this); }

	// called with a message when a writer's destructor couldn't save; prints to stderr unless set
	static void setSaveErrorHandler(std::function<void(const string &message)> handler);

	// writes the file (see the class comment); throws on failure
	void save() const;

private:
	string filename;
	CDataTree tree;

	static std::function<void(const string &)> saveErrorHandler;
};

#endif
