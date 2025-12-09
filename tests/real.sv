class TestReal;
    rand real x;
    rand real y;
    rand real z;
    rand real w;

    constraint c_basic_real {
        // Comparison constraints
        x > 10.0;
        x < 100.0;
        y >= x;
        y <= 50.0;

        // Logical constraint
        (x + y) == z;

        // Real-specific constraints for w
        w > 1.0;
        w < 5.0;
        w != 3.0;
    }
endclass : TestReal