#include "../src/agent.hpp"
#include <cassert>

int main() {
    using namespace ailc;
    Agent cube;
    Observation o;
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    assert(cube.decide(o).button == Button::Jump);

    Agent safeCube;
    o.hazardDistance = 120.f;
    assert(safeCube.decide(o).button == Button::None);

    Agent learning;
    auto before = learning.timing().lead();
    learning.learnLateDeath();
    assert(learning.timing().lead() > before);
    assert(learning.timing().deaths == 1);

    Agent dead;
    o.alive = false;
    assert(dead.decide(o).button == Button::None);

    Agent ship;
    o = {};
    o.mode = Mode::Ship;
    o.safeHalfHeight = 20.f;
    o.playerY = 10.f;
    o.safeCenterY = 50.f;
    o.verticalVelocity = 0.f;
    o.horizontalSpeed = 300.f;
    o.hazardDistance = 40.f;
    assert(ship.decide(o).hold);

    Agent ufo;
    o.mode = Mode::Ufo;
    o.playerY = 0.f;
    o.safeCenterY = 50.f;
    o.safeHalfHeight = 20.f;
    o.verticalVelocity = -10.f;
    o.hazardDistance = 30.f;
    assert(ufo.decide(o).button == Button::Jump);
}
