# core: ti99
Feature: Pictures of F1, F5 (core, Input) and F8 of the ti99 core (T280 ux-review; emulator pictures for the UX look, nothing asserted on pixels)

  Scenario: Home, the core's settings
    Given the menu is open
    Then I save the picture "ti99-f1-home"
    When I press F5
    Then I save the picture "ti99-f5-core"

  Scenario: F5 Video, Audio, Input
    Given the menu is open on F5 tab 2
    Then I save the picture "ti99-f5-video"
    When I press 3
    Then I save the picture "ti99-f5-audio"
    When I press 4
    Then I save the picture "ti99-f5-input"

  Scenario: the System area F8
    Given the menu is open on F8
    Then I save the picture "ti99-f8-system"
