namespace Zoo {
	interface IFeedable {
		void Feed(int amount);
	}

	class Animal {
		public int Weight { get; set; }
		public virtual void Speak() {}
	}

	class Dog : Animal, IFeedable {
		private int age;
		public void Feed(int amount) {}
	}
}
