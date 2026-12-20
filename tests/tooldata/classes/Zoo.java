package zoo;

interface Feedable {
	void feed(int amount);
}

class Animal {
	int weight;
	void speak() {}
}

class Dog extends Animal implements Feedable {
	private int age;
	public void feed(int amount) {}
	static class Collar {
		int size;
	}
}
