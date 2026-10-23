#include <catch2/catch_test_macros.hpp>

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/model/Document.hpp>

namespace {

class RenameDocumentCommand final : public opencad2d::core::commands::Command {
public:
    explicit RenameDocumentCommand(std::string newName)
        : newName_{std::move(newName)} {}

    [[nodiscard]] std::string_view description() const noexcept override {
        return "Rename Document";
    }

    void execute(opencad2d::core::model::Document& document) override {
        previousName_ = document.name();
        document.setName(newName_);
    }

    void undo(opencad2d::core::model::Document& document) override {
        document.setName(previousName_);
    }

private:
    std::string newName_;
    std::string previousName_;
};

} // namespace

TEST_CASE("Tolerance isClose compares floating point numbers within EPS", "[core][geometry]") {
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::isZero;

    CHECK(isClose(1.0, 1.0 + 1e-10));
    CHECK_FALSE(isClose(1.0, 1.0 + 1e-6));
    CHECK(isZero(1e-12));
}

TEST_CASE("Vec2 computes vector operations and Euclidean distance", "[core][geometry]") {
    using opencad2d::core::geometry::areClose;
    using opencad2d::core::geometry::isClose;
    using opencad2d::core::geometry::Vec2;

    constexpr Vec2 a{3.0, 4.0};
    constexpr Vec2 b{1.0, -2.0};

    CHECK(areClose(a + b, Vec2{4.0, 2.0}));
    CHECK(areClose(a - b, Vec2{2.0, 6.0}));
    CHECK(isClose(a.length(), 5.0));
}

TEST_CASE("UndoStack executes command and restores initial state on undo", "[core][commands]") {
    opencad2d::core::model::Document doc;
    opencad2d::core::commands::UndoStack undoStack;

    REQUIRE(doc.name() == "Rysunek1");
    REQUIRE_FALSE(undoStack.canUndo());

    undoStack.executeAndPush(std::make_unique<RenameDocumentCommand>("Projekt_Uczelnia"), doc);
    CHECK(doc.name() == "Projekt_Uczelnia");
    CHECK(undoStack.canUndo());
    CHECK_FALSE(undoStack.canRedo());

    undoStack.undo(doc);
    CHECK(doc.name() == "Rysunek1");
    CHECK_FALSE(undoStack.canUndo());
    CHECK(undoStack.canRedo());

    undoStack.redo(doc);
    CHECK(doc.name() == "Projekt_Uczelnia");
}
