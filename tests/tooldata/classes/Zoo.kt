package zoo

interface Feedable {
	fun feed(amount: Int)
}

class Dog(val name: String) : Feedable {
	var age: Int = 0
	override fun feed(amount: Int) {}
}
