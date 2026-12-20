import abc


class Animal(metaclass=abc.ABCMeta):
    kind = "animal"

    def speak(self):
        pass


class Dog(Animal, dict):
    def feed(self, amount):
        self.amount = amount

    class Collar:
        def size(self):
            return 1
