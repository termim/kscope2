// Classes for the class queries; the line numbers are part of the tests.
#ifndef ZOO_H
#define ZOO_H

#include <QObject>

class Dog
{
public:
	int globalTag;
	void sit();
};

namespace zoo {

template<class K, class V>
class Table
{
public:
	V find(const K& key) const;
	V m_last;
};

class Animal : public QObject
{
	Q_OBJECT

public:
	virtual void speak() = 0;
	void feed(int amount);
	void feed(const char* food);

signals:
	void hungry(int level);

public slots:
	void slotWake();

protected:
	int m_weight;

	struct Tail
	{
		int length;
	};

	union
	{
		int m_cage;
		char m_code;
	};

	struct
	{
		int x;
		int y;
	} m_place;

	enum { Small, Large };
};

class Walker
{
public:
	void walk();
};

class Dog : public ::Dog, protected virtual Animal, private Walker
{
public:
	enum Breed { Collie, Beagle };
	void speak() override;
	void slotBark();
	int age() const { return m_age; }

private:
	int m_age;
};

class Puppy : public Dog
{
public:
	void play();
};

class Register : public Table<int, Table<char, int> >, public Walker
{
public:
	~Register();
};

} // namespace zoo

class Poodle : public Dog
{
};

struct Sheep : zoo::Animal
{
	int wool;
};

#endif
