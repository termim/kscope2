<?php
namespace Zoo\Big;

interface Feedable {
	public function feed($amount);
}

class Animal {
	public $weight;
	public function speak() {}
}

class Cat extends Animal implements Feedable {
	private $age;
	public function feed($amount) {}
}
