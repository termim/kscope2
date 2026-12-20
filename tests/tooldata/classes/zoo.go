package zoo

type Animal struct {
	weight int
}

type Dog struct {
	Animal
	age int
}

type Feeder interface {
	Feed(amount int)
}
