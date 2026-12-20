module Feedable
  def feed(amount)
  end
end

class Animal
  def speak
  end
end

class Dog < Animal
  include Feedable

  def bark
  end
end
