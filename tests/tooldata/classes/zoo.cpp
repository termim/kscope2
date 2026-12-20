// Methods outside of their classes; the line numbers are part of the tests.
#include "zoo.h"

void Dog::sit()
{
}

void zoo::Animal::feed(int amount)
{
	m_weight += amount;
}

void zoo::Animal::feed(const char* food)
{
	m_weight += food[0];
}

void zoo::Puppy::play()
{
}

// No class Ghost is declared here
void Ghost::haunt()
{
}
