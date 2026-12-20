interface Feedable {
	feed(amount: number): void;
}

class Animal {
	weight: number;
	speak(): void {}
}

class Dog extends Animal implements Feedable {
	private age: number;
	feed(amount: number): void {}
}
