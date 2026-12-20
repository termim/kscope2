trait Feed {
    fn feed(&mut self, amount: i32);
}

struct Dog {
    age: i32,
}

impl Feed for Dog {
    fn feed(&mut self, amount: i32) {
        self.age += amount;
    }
}
