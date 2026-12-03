# core: coleco
Feature: Pictures of F1, F3, F5 (core, Input) and F8 of the ColecoVision core (T281 ux-review; emulator pictures for the UX look, nothing asserted on pixels)

  Scenario: Home with the empty cartridge slot
    Given the menu is open
    Then I save the picture "coleco-f1-home"

  Scenario: F5 the core's settings and the Input tab
    Given the menu is open on F5
    Then I save the picture "coleco-f5-core"
    When I press cursor-down 4 times
    Then I save the picture "coleco-f5-core-end"
    Given the menu is open on F5 tab 4
    Then I save the picture "coleco-f5-input"

  Scenario: the Library sheet of a cartridge image
    Given the menu is open on F3
    And I go up to the top of the medium "USB0"
    When I move to the file "games"
    And I press RETURN
    And I move to the file "test.col"
    And I press RETURN
    Then the sheet is open for "test.col"
    And the sheet lists "Run cartridge"
    And I save the picture "coleco-f3-sheet-col"

  Scenario: the cartridge runs, Home with it in the slot
    Given the menu is open on F3
    And I go up to the top of the medium "USB0"
    When I move to the file "games"
    And I press RETURN
    And I move to the file "test.col"
    And I press RETURN
    And I press RETURN
    And I wait 3000 ms
    And the menu is open on F1
    Then I save the picture "coleco-f1-cartridge"

  Scenario: the System area F8
    Given the menu is open on F8
    Then I save the picture "coleco-f8-system"
